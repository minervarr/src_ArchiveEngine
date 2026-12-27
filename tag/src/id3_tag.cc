#include "tag_internal.hh"

#include <map>

namespace arc::tagimpl {
namespace {

constexpr size_t kNewPadding = 2048;

// Property name -> ID3v2.4 text frame. Anything not listed becomes TXXX:<NAME>, which is what other tag
// libraries do and what players read back as a custom field.
const std::map<std::string, std::string> &frame_table() {
    static const std::map<std::string, std::string> t = {
        {"TITLE", "TIT2"},     {"ARTIST", "TPE1"},  {"ALBUM", "TALB"},   {"ALBUMARTIST", "TPE2"},
        {"COMPOSER", "TCOM"},  {"GENRE", "TCON"},   {"COPYRIGHT", "TCOP"}, {"ISRC", "TSRC"},
        {"LABEL", "TPUB"},     {"MEDIA", "TMED"},   {"DATE", "TDRC"},    {"RELEASEDATE", "TDRL"},
    };
    return t;
}

struct Frame {
    std::string id;                    // TIT2, TXXX, COMM ...
    std::string desc;                  // TXXX / COMM description
    std::vector<std::string> values;
};

void put_syncsafe(std::vector<uint8_t> &v, uint32_t x) {
    v.push_back(uint8_t((x >> 21) & 0x7F)); v.push_back(uint8_t((x >> 14) & 0x7F));
    v.push_back(uint8_t((x >> 7) & 0x7F));  v.push_back(uint8_t(x & 0x7F));
}

void put_frame(std::vector<uint8_t> &out, const std::string &id, const std::vector<uint8_t> &body) {
    put_str(out, id);
    put_syncsafe(out, (uint32_t)body.size());
    out.push_back(0); out.push_back(0);   // no flags
    out.insert(out.end(), body.begin(), body.end());
}

// 3 = UTF-8, the only encoding written. Several values are separated by a NUL (ID3v2.4).
void join_values(std::vector<uint8_t> &body, const std::vector<std::string> &values) {
    for (size_t i = 0; i < values.size(); ++i) {
        if (i) body.push_back(0);
        put_str(body, values[i]);
    }
}

Frame &frame_for(std::vector<Frame> &frames, const std::string &id, const std::string &desc) {
    for (auto &f : frames) if (f.id == id && f.desc == desc) return f;
    frames.push_back({id, desc, {}});
    return frames.back();
}

}  // namespace

Result<void> write_id3(const std::string &path, const TagData &tags) {
    if (!tags.clear_existing)
        return tag_error("merging into an existing ID3 tag is not supported; write with clear_existing = true");

    File f;
    if (!f.open(path, "rb")) return tag_error("cannot open audio file for tagging: " + path);
    const uint64_t fileSize = f.size();
    uint8_t h[10] = {0};
    if (!f.read(h, 4)) return tag_error("file too short: " + path);
    uint64_t oldTag = 0;                         // bytes the existing ID3v2 tag occupies
    if (h[0] == 'I' && h[1] == 'D' && h[2] == '3') {
        if (!f.read(h + 4, 6)) return tag_error("truncated ID3 header: " + path);
        if ((h[6] | h[7] | h[8] | h[9]) & 0x80) return tag_error("invalid ID3 size: " + path);
        oldTag = 10 + ((uint64_t(h[6]) << 21) | (uint64_t(h[7]) << 14) | (uint64_t(h[8]) << 7) | h[9]);
        if (h[5] & 0x10) oldTag += 10;           // footer
        if (oldTag > fileSize) return tag_error("ID3 tag runs past the end of the file: " + path);
    }
    f.close();

    // ── group the fields into frames ──
    std::vector<Frame> frames;
    std::string trackNo, trackTotal, discNo, discTotal, year;
    bool haveDate = false;
    for (const auto &[rawKey, value] : tags.fields) {
        const std::string key = upper_ascii(rawKey);
        if (key.empty() || value.empty()) continue;
        if (key == "TRACKNUMBER") { trackNo = value; continue; }
        if (key == "TRACKTOTAL" || key == "TOTALTRACKS") { trackTotal = value; continue; }
        if (key == "DISCNUMBER") { discNo = value; continue; }
        if (key == "DISCTOTAL" || key == "TOTALDISCS") { discTotal = value; continue; }
        if (key == "YEAR") { year = value; continue; }          // only used when there is no DATE
        if (key == "COMMENT") { frame_for(frames, "COMM", "").values.push_back(value); continue; }
        auto it = frame_table().find(key);
        if (it != frame_table().end()) {
            if (key == "DATE") haveDate = true;
            frame_for(frames, it->second, "").values.push_back(value);
        } else {
            frame_for(frames, "TXXX", key).values.push_back(value);
        }
    }
    if (!haveDate && !year.empty()) frame_for(frames, "TDRC", "").values.push_back(year);
    auto numberOf = [](const std::string &no, const std::string &total) {
        if (no.empty()) return std::string();
        return (total.empty() || no.find('/') != std::string::npos) ? no : no + "/" + total;
    };
    if (auto s = numberOf(trackNo, trackTotal); !s.empty()) frame_for(frames, "TRCK", "").values.push_back(s);
    if (auto s = numberOf(discNo, discTotal); !s.empty()) frame_for(frames, "TPOS", "").values.push_back(s);

    // ── serialise ──
    std::vector<uint8_t> body;
    for (const auto &fr : frames) {
        std::vector<uint8_t> b;
        b.push_back(3);                                   // UTF-8
        if (fr.id == "TXXX") { put_str(b, fr.desc); b.push_back(0); join_values(b, fr.values); }
        else if (fr.id == "COMM") { put_str(b, "eng"); b.push_back(0); join_values(b, fr.values); }
        else join_values(b, fr.values);
        put_frame(body, fr.id, b);
    }
    if (tags.cover) {
        std::vector<uint8_t> b;
        b.push_back(3);
        put_str(b, tags.cover->mime_type); b.push_back(0);
        b.push_back(3);                                   // front cover
        b.push_back(0);                                   // empty description
        b.insert(b.end(), tags.cover->data.begin(), tags.cover->data.end());
        put_frame(body, "APIC", b);
    }
    if (body.size() > 0x0FFFFFFFu - kNewPadding) return tag_error("ID3 tag too large: " + path);

    // ── in place when the old tag area can hold it (zero padding takes up the slack) ──
    const uint64_t needed = 10 + body.size();
    const bool inPlace = oldTag >= needed && oldTag > 0;
    const uint64_t area = inPlace ? oldTag : needed + kNewPadding;
    std::vector<uint8_t> out = {'I', 'D', '3', 4, 0, 0};
    put_syncsafe(out, (uint32_t)(area - 10));
    out.insert(out.end(), body.begin(), body.end());
    out.resize((size_t)area, 0);

    return inPlace ? overwrite_head(path, out) : rewrite_with_head(path, out, oldTag);
}

}  // namespace arc::tagimpl
