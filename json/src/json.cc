#include "arc/json.hh"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace arc::json {

namespace {

[[noreturn]] void fail(const std::string &msg) { throw Error(msg); }

const char *kind_name(Value::Kind k) {
    switch (k) {
        case Value::Kind::Null: return "null";
        case Value::Kind::Bool: return "boolean";
        case Value::Kind::Int:
        case Value::Kind::Double: return "number";
        case Value::Kind::String: return "string";
        case Value::Kind::Array: return "array";
        case Value::Kind::Object: return "object";
        default: return "discarded";
    }
}

void append_utf8(std::string &out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// Length of the well-formed UTF-8 sequence at p (RFC 3629: no overlongs, no surrogates, <= U+10FFFF), 0 if invalid.
int utf8_len(const unsigned char *p, const unsigned char *end) {
    unsigned char c = p[0];
    if (c < 0x80) return 1;
    auto cont = [&](int i) { return p + i < end && (p[i] & 0xC0) == 0x80; };
    if (c >= 0xC2 && c <= 0xDF) return cont(1) ? 2 : 0;
    if (c >= 0xE0 && c <= 0xEF) {
        if (!cont(1) || !cont(2)) return 0;
        if (c == 0xE0 && p[1] < 0xA0) return 0;
        if (c == 0xED && p[1] > 0x9F) return 0;
        return 3;
    }
    if (c >= 0xF0 && c <= 0xF4) {
        if (!cont(1) || !cont(2) || !cont(3)) return 0;
        if (c == 0xF0 && p[1] < 0x90) return 0;
        if (c == 0xF4 && p[1] > 0x8F) return 0;
        return 4;
    }
    return 0;
}

} // namespace

// ── parser ──────────────────────────────────────────────────────────────────

class Parser {
public:
    Parser(const char *b, const char *e) : p_(b), end_(e), begin_(b) {}

    Value run() {
        Value v;
        ws();
        value(v, 0);
        ws();
        if (p_ != end_) err("unexpected trailing characters");
        return v;
    }

private:
    const char *p_, *end_, *begin_;

    [[noreturn]] void err(const char *what) {
        fail(std::string("JSON parse error at byte ") + std::to_string(p_ - begin_) + ": " + what);
    }
    void ws() {
        while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r')) ++p_;
    }
    bool lit(const char *s, size_t n) {
        if (static_cast<size_t>(end_ - p_) < n || std::memcmp(p_, s, n) != 0) return false;
        p_ += n;
        return true;
    }

    void value(Value &out, int depth) {
        if (depth > kMaxDepth) err("nesting too deep");
        if (p_ >= end_) err("unexpected end of input");
        switch (*p_) {
            case '{': object(out, depth); return;
            case '[': array(out, depth); return;
            case '"': out.kind_ = Value::Kind::String; string(out.s_); return;
            case 't': if (!lit("true", 4)) err("invalid literal"); out = Value(true); return;
            case 'f': if (!lit("false", 5)) err("invalid literal"); out = Value(false); return;
            case 'n': if (!lit("null", 4)) err("invalid literal"); out = Value(); return;
            default: number(out);
        }
    }

    void array(Value &out, int depth) {
        ++p_;
        out.kind_ = Value::Kind::Array;
        ws();
        if (p_ < end_ && *p_ == ']') { ++p_; return; }
        for (;;) {
            out.a_.emplace_back();
            ws();
            value(out.a_.back(), depth + 1);
            ws();
            if (p_ >= end_) err("unterminated array");
            if (*p_ == ',') { ++p_; continue; }
            if (*p_ == ']') { ++p_; return; }
            err("expected ',' or ']'");
        }
    }

    void object(Value &out, int depth) {
        ++p_;
        out.kind_ = Value::Kind::Object;
        ws();
        if (p_ < end_ && *p_ == '}') { ++p_; return; }
        for (;;) {
            ws();
            if (p_ >= end_ || *p_ != '"') err("expected a string key");
            out.o_.emplace_back();
            string(out.o_.back().first);
            ws();
            if (p_ >= end_ || *p_ != ':') err("expected ':'");
            ++p_;
            ws();
            value(out.o_.back().second, depth + 1);
            ws();
            if (p_ >= end_) err("unterminated object");
            if (*p_ == ',') { ++p_; continue; }
            if (*p_ == '}') { ++p_; return; }
            err("expected ',' or '}'");
        }
    }

    uint32_t hex4() {
        if (end_ - p_ < 4) err("bad \\u escape");
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = *p_++;
            v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0';
            else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
            else err("bad \\u escape");
        }
        return v;
    }

    void string(std::string &out) {
        ++p_;   // opening quote
        for (;;) {
            // Copy the longest run of plain ASCII in one go.
            const char *run = p_;
            while (p_ < end_) {
                unsigned char c = static_cast<unsigned char>(*p_);
                if (c == '"' || c == '\\' || c < 0x20 || c >= 0x80) break;
                ++p_;
            }
            out.append(run, p_ - run);
            if (p_ >= end_) err("unterminated string");
            unsigned char c = static_cast<unsigned char>(*p_);
            if (c == '"') { ++p_; return; }
            if (c < 0x20) err("control character in string");
            if (c >= 0x80) {
                int n = utf8_len(reinterpret_cast<const unsigned char *>(p_),
                                 reinterpret_cast<const unsigned char *>(end_));
                if (!n) err("invalid UTF-8");
                out.append(p_, n);
                p_ += n;
                continue;
            }
            ++p_;   // backslash
            if (p_ >= end_) err("unterminated string");
            char e = *p_++;
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp = hex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (end_ - p_ < 6 || p_[0] != '\\' || p_[1] != 'u') err("lone high surrogate");
                        p_ += 2;
                        uint32_t lo = hex4();
                        if (lo < 0xDC00 || lo > 0xDFFF) err("bad surrogate pair");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        err("lone low surrogate");
                    }
                    append_utf8(out, cp);
                    break;
                }
                default: err("invalid escape");
            }
        }
    }

    // strtod needs a terminator (hence the copy) and is locale-sensitive, but JSON only has '.'.
    static double strtod_range(const char *b, const char *e) {
        std::string tmp(b, e);
        return std::strtod(tmp.c_str(), nullptr);
    }

    void number(Value &out) {
        const char *s = p_;
        bool integer = true;
        if (p_ < end_ && *p_ == '-') ++p_;
        if (p_ >= end_) err("invalid number");
        if (*p_ == '0') {
            ++p_;
        } else if (*p_ >= '1' && *p_ <= '9') {
            while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
        } else {
            err("invalid value");
        }
        if (p_ < end_ && *p_ == '.') {
            integer = false;
            ++p_;
            if (p_ >= end_ || *p_ < '0' || *p_ > '9') err("digit expected after '.'");
            while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
        }
        if (p_ < end_ && (*p_ == 'e' || *p_ == 'E')) {
            integer = false;
            ++p_;
            if (p_ < end_ && (*p_ == '+' || *p_ == '-')) ++p_;
            if (p_ >= end_ || *p_ < '0' || *p_ > '9') err("digit expected in exponent");
            while (p_ < end_ && *p_ >= '0' && *p_ <= '9') ++p_;
        }
        if (integer) {
            int64_t v = 0;
            auto r = std::from_chars(s, p_, v);
            if (r.ec == std::errc() && r.ptr == p_) { out = Value(static_cast<long long>(v)); return; }
            // out of int64 range: falls through to double
        }
        double d = 0;
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
        auto r = std::from_chars(s, p_, d);
        if (r.ec == std::errc::result_out_of_range) d = strtod_range(s, p_);
        else if (r.ec != std::errc()) err("invalid number");
#else
        d = strtod_range(s, p_);
#endif
        if (!std::isfinite(d)) err("number out of range");   // JSON cannot represent infinity; underflow gives 0
        out = Value(d);
    }
};

Value Value::parse(std::string_view text, bool allow_exceptions) {
    try {
        return Parser(text.data(), text.data() + text.size()).run();
    } catch (const Error &) {
        if (allow_exceptions) throw;
        Value v;
        v.kind_ = Kind::Discarded;
        return v;
    }
}

// ── access ──────────────────────────────────────────────────────────────────

const Value *Value::find(std::string_view key) const {
    if (kind_ != Kind::Object) return nullptr;
    for (size_t i = o_.size(); i-- > 0;) {   // last occurrence wins
        if (o_[i].first == key) return &o_[i].second;
    }
    return nullptr;
}

const Value &Value::at(std::string_view key) const {
    if (kind_ != Kind::Object) fail(std::string("cannot use at() with ") + kind_name(kind_));
    const Value *v = find(key);
    if (!v) fail("key '" + std::string(key) + "' not found");
    return *v;
}

Value &Value::operator[](std::string_view key) {
    if (kind_ == Kind::Null) kind_ = Kind::Object;
    if (kind_ != Kind::Object) fail(std::string("cannot use operator[] with ") + kind_name(kind_));
    for (size_t i = o_.size(); i-- > 0;) {
        if (o_[i].first == key) return o_[i].second;
    }
    o_.emplace_back(std::string(key), Value());
    return o_.back().second;
}

size_t Value::size() const {
    switch (kind_) {
        case Kind::Array: return a_.size();
        case Kind::Object: return o_.size();
        case Kind::Null: return 0;
        default: return 1;
    }
}

const Value &Value::at(size_t index) const {
    if (kind_ != Kind::Array) fail(std::string("cannot use at() with ") + kind_name(kind_));
    if (index >= a_.size()) fail("array index out of range");
    return a_[index];
}

void Value::push_back(Value v) {
    if (kind_ == Kind::Null) kind_ = Kind::Array;
    if (kind_ != Kind::Array) fail(std::string("cannot use push_back() with ") + kind_name(kind_));
    a_.push_back(std::move(v));
}

bool Value::as_bool() const {
    if (kind_ != Kind::Bool) fail(std::string("type must be boolean, but is ") + kind_name(kind_));
    return i_ != 0;
}
int64_t Value::as_int64() const {
    if (kind_ == Kind::Int) return i_;
    if (kind_ == Kind::Double) return static_cast<int64_t>(d_);
    fail(std::string("type must be number, but is ") + kind_name(kind_));
}
double Value::as_double() const {
    if (kind_ == Kind::Double) return d_;
    if (kind_ == Kind::Int) return static_cast<double>(i_);
    fail(std::string("type must be number, but is ") + kind_name(kind_));
}
const std::string &Value::as_string() const {
    if (kind_ != Kind::String) fail(std::string("type must be string, but is ") + kind_name(kind_));
    return s_;
}

bool operator==(const Value &a, const Value &b) {
    if (a.is_number() && b.is_number()) {
        if (a.kind_ == Value::Kind::Int && b.kind_ == Value::Kind::Int) return a.i_ == b.i_;
        return a.as_double() == b.as_double();
    }
    if (a.kind_ != b.kind_) return false;
    switch (a.kind_) {
        case Value::Kind::Bool: return a.i_ == b.i_;
        case Value::Kind::String: return a.s_ == b.s_;
        case Value::Kind::Array: return a.a_ == b.a_;
        case Value::Kind::Object: {
            // Compare as maps (last occurrence wins, order irrelevant).
            for (const auto &m : a.o_) {
                const Value *o = b.find(m.first);
                if (!o || !(*a.find(m.first) == *o)) return false;
            }
            for (const auto &m : b.o_) {
                if (!a.find(m.first)) return false;
            }
            return true;
        }
        default: return true;
    }
}

// ── conversions ─────────────────────────────────────────────────────────────

void from_json(const Value &j, bool &out) { out = j.as_bool(); }
void from_json(const Value &j, std::string &out) { out = j.as_string(); }
void from_json(const Value &j, double &out) { out = j.as_double(); }
void from_json(const Value &j, float &out) { out = static_cast<float>(j.as_double()); }
void from_json(const Value &j, Value &out) { out = j; }

// ── serializer ──────────────────────────────────────────────────────────────

namespace {

void dump_string(std::string &out, const std::string &s) {
    static const char *hex = "0123456789abcdef";
    out += '"';
    size_t run = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 0x20 && c != '"' && c != '\\') continue;
        out.append(s, run, i - run);
        run = i + 1;
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15];
        }
    }
    out.append(s, run, std::string::npos);
    out += '"';
}

void dump_double(std::string &out, double d) {
    if (!std::isfinite(d)) { out += "null"; return; }   // JSON has no NaN/Infinity
    char buf[40];
    size_t n;
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    auto r = std::to_chars(buf, buf + sizeof buf, d);
    n = static_cast<size_t>(r.ptr - buf);
#else
    n = static_cast<size_t>(std::snprintf(buf, sizeof buf, "%.17g", d));
#endif
    out.append(buf, n);
    if (std::none_of(buf, buf + n, [](char c) { return c == '.' || c == 'e' || c == 'E'; })) out += ".0";
}

} // namespace

void Value::dump_to(std::string &out, int indent, int level) const {
    auto newline = [&](int lv) {
        if (indent < 0) return;
        out += '\n';
        out.append(static_cast<size_t>(indent) * static_cast<size_t>(lv), ' ');
    };
    switch (kind_) {
        case Kind::Null:
        case Kind::Discarded: out += "null"; break;
        case Kind::Bool: out += i_ ? "true" : "false"; break;
        case Kind::Int: out += std::to_string(i_); break;
        case Kind::Double: dump_double(out, d_); break;
        case Kind::String: dump_string(out, s_); break;
        case Kind::Array:
            if (a_.empty()) { out += "[]"; break; }
            out += '[';
            for (size_t i = 0; i < a_.size(); ++i) {
                if (i) out += ',';
                newline(level + 1);
                a_[i].dump_to(out, indent, level + 1);
            }
            newline(level);
            out += ']';
            break;
        case Kind::Object: {
            if (o_.empty()) { out += "{}"; break; }
            // Sorted, last occurrence wins.
            std::vector<const Member *> sorted;
            sorted.reserve(o_.size());
            for (const Member &m : o_) sorted.push_back(&m);
            std::stable_sort(sorted.begin(), sorted.end(),
                             [](const Member *a, const Member *b) { return a->first < b->first; });
            std::vector<const Member *> uniq;
            for (const Member *m : sorted) {
                if (!uniq.empty() && uniq.back()->first == m->first) uniq.back() = m;
                else uniq.push_back(m);
            }
            out += '{';
            for (size_t i = 0; i < uniq.size(); ++i) {
                if (i) out += ',';
                newline(level + 1);
                dump_string(out, uniq[i]->first);
                out += indent < 0 ? ":" : ": ";
                uniq[i]->second.dump_to(out, indent, level + 1);
            }
            newline(level);
            out += '}';
            break;
        }
    }
}

std::string Value::dump(int indent) const {
    std::string out;
    dump_to(out, indent, 0);
    return out;
}

} // namespace arc::json
