#pragma once

// arc::json - a compact JSON document model: strict RFC 8259 parser, serializer, typed accessors.
//
//  * Objects keep insertion order; a repeated key resolves to its LAST occurrence (like nlohmann and serde_json).
//    dump() writes keys sorted and de-duplicated, so output is deterministic.
//  * Numbers without '.', 'e' or 'E' that fit int64 are Int, everything else is Double.
//  * Strings are validated as UTF-8 on parse. Nesting is limited to kMaxDepth.
//  * Conversion to C++ types: get<T>() / get_to(T&) for bool, integers, floating point, std::string,
//    std::vector<T>, std::optional<T> (null -> nullopt), std::shared_ptr<T> (null -> nullptr), and any T for
//    which `void from_json(const arc::json::Value&, T&)` is found by argument-dependent lookup.
//    A type mismatch throws arc::json::Error.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace arc::json {

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

constexpr int kMaxDepth = 512;

class Value {
public:
    enum class Kind : uint8_t { Null, Bool, Int, Double, String, Array, Object, Discarded };
    using Array = std::vector<Value>;
    using Member = std::pair<std::string, Value>;
    using Object = std::vector<Member>;

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool v) : kind_(Kind::Bool), i_(v) {}
    Value(int v) : kind_(Kind::Int), i_(v) {}
    Value(unsigned v) : kind_(Kind::Int), i_(v) {}
    Value(long v) : kind_(Kind::Int), i_(v) {}
    Value(long long v) : kind_(Kind::Int), i_(v) {}
    Value(unsigned long v) : kind_(Kind::Int), i_(static_cast<int64_t>(v)) {}
    Value(unsigned long long v) : kind_(Kind::Int), i_(static_cast<int64_t>(v)) {}
    Value(double v) : kind_(Kind::Double), d_(v) {}
    Value(const char *v) : kind_(Kind::String), s_(v) {}
    Value(std::string v) : kind_(Kind::String), s_(std::move(v)) {}

    static Value array() { Value v; v.kind_ = Kind::Array; return v; }
    static Value object() { Value v; v.kind_ = Kind::Object; return v; }

    // Parses a whole document. Throws Error on malformed input, or returns a "discarded" value when
    // `allow_exceptions` is false.
    static Value parse(std::string_view text, bool allow_exceptions = true);

    Kind kind() const { return kind_; }
    bool is_null() const { return kind_ == Kind::Null; }
    bool is_boolean() const { return kind_ == Kind::Bool; }
    bool is_number() const { return kind_ == Kind::Int || kind_ == Kind::Double; }
    bool is_number_integer() const { return kind_ == Kind::Int; }
    bool is_string() const { return kind_ == Kind::String; }
    bool is_array() const { return kind_ == Kind::Array; }
    bool is_object() const { return kind_ == Kind::Object; }
    bool is_discarded() const { return kind_ == Kind::Discarded; }

    // Object access. find() returns nullptr when absent; at() throws.
    const Value *find(std::string_view key) const;
    bool contains(std::string_view key) const { return find(key) != nullptr; }
    const Value &at(std::string_view key) const;
    // Mutable access: a null value becomes an object, a missing key is inserted as null.
    Value &operator[](std::string_view key);

    // Array access.
    size_t size() const;
    bool empty() const { return size() == 0; }
    const Value &at(size_t index) const;
    void push_back(Value v);
    const Value *begin() const { return kind_ == Kind::Array ? a_.data() : nullptr; }
    const Value *end() const { return kind_ == Kind::Array ? a_.data() + a_.size() : nullptr; }
    const Array &items() const { return a_; }
    const Object &members() const { return o_; }

    // Raw scalar reads (throw Error on a different kind). as_int64/as_double accept both number kinds.
    bool as_bool() const;
    int64_t as_int64() const;
    double as_double() const;
    const std::string &as_string() const;

    // Value of `key` converted to T, or `fallback` when the key is absent, null or of another type.
    template <typename T>
    T value(std::string_view key, T fallback) const {
        const Value *v = find(key);
        if (!v || v->is_null()) return fallback;
        try { return v->get<T>(); } catch (const Error &) { return fallback; }
    }
    std::string value(std::string_view key, const char *fallback) const {
        return value<std::string>(key, std::string(fallback));
    }

    template <typename T>
    T get() const {
        T out{};
        get_to(out);
        return out;
    }
    template <typename T>
    void get_to(T &out) const {
        from_json(*this, out);   // ADL: the overloads below plus the caller's own types
    }

    // indent < 0: compact; otherwise pretty-printed with that many spaces per level.
    std::string dump(int indent = -1) const;

    friend bool operator==(const Value &a, const Value &b);
    friend bool operator!=(const Value &a, const Value &b) { return !(a == b); }

private:
    friend class Parser;
    void dump_to(std::string &out, int indent, int level) const;

    Kind kind_ = Kind::Null;
    int64_t i_ = 0;
    double d_ = 0;
    std::string s_;
    Array a_;
    Object o_;
};

// ── conversions ─────────────────────────────────────────────────────────────

void from_json(const Value &j, bool &out);
void from_json(const Value &j, std::string &out);
void from_json(const Value &j, double &out);
void from_json(const Value &j, float &out);
void from_json(const Value &j, Value &out);

template <typename I, typename = std::enable_if_t<std::is_integral_v<I> && !std::is_same_v<I, bool>>>
void from_json(const Value &j, I &out) {
    out = static_cast<I>(j.is_number_integer() ? j.as_int64() : static_cast<int64_t>(j.as_double()));
}

template <typename T>
void from_json(const Value &j, std::vector<T> &out) {
    if (!j.is_array()) throw Error("expected an array");
    out.clear();
    out.reserve(j.size());
    for (const Value &e : j) {
        T t{};
        from_json(e, t);
        out.push_back(std::move(t));
    }
}

template <typename T>
void from_json(const Value &j, std::optional<T> &out) {
    if (j.is_null()) { out.reset(); return; }
    T t{};
    from_json(j, t);
    out = std::move(t);
}

template <typename T>
void from_json(const Value &j, std::shared_ptr<T> &out) {
    if (j.is_null()) { out.reset(); return; }
    auto p = std::make_shared<T>();
    from_json(j, *p);
    out = std::move(p);
}

} // namespace arc::json
