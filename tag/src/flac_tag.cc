#include "tag_internal.hh"

namespace arc::tagimpl {
namespace {

constexpr uint8_t kStreamInfo = 0, kPadding = 1, kVorbis = 4, kPicture = 6;
constexpr size_t kMaxBlock = (1u << 24) - 1;
constexpr size_t kNewPadding = 4096;   // headroom left after a rewrite so the next edit can patch in place

struct Block {
    uint8_t type = 0;
    std::vector<uint8_t> data;
};

uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }

// "KEY=value" pairs of an existing Vorbis comment (merge mode only).
bool parse_vorbis(const std::vector<uint8_t> &d, std::string &vendor, std::vector<std::string> &entries) {
    if (d.size() < 8) return false;
    size_t at = 0;
    uint32_t vl = le32(&d[at]); at += 4;
    if (vl > d.size() - at || d.size() - at - vl < 4) return false;
    vendor.assign((const char *)&d[at], vl); at += vl;
    uint32_t n = le32(&d[at]); at += 4;
    for (uint32_t i = 0; i < n; ++i) {
        if (d.size() - at < 4) return false;
        uint32_t l = le32(&d[at]); at += 4;
        if (l > d.size() - at) return false;
        entries.emplace_back((const char *)&d[at], l); at += l;
    }
    return true;
}

bool valid_key(const std::string &k) {
    if (k.empty()) return false;
    for (unsigned char c : k) if (c < 0x20 || c > 0x7D || c == '=') return false;
    return true;
}

std::vector<uint8_t> build_picture(const CoverArt &c) {
    ImageInfo info;
    image_info(c.data, info);
    std::vector<uint8_t> v;
    put_be32(v, 3);                                   // front cover
    put_be32(v, (uint32_t)c.mime_type.size());
    put_str(v, c.mime_type);
    put_be32(v, 0);                                   // description: empty
    put_be32(v, info.width);
    put_be32(v, info.height);
    put_be32(v, info.depth);
    put_be32(v, 0);                                   // indexed colours: 0 = not indexed
    put_be32(v, (uint32_t)c.data.size());
    v.insert(v.end(), c.data.begin(), c.data.end());
    return v;
}

void append_block(std::vector<uint8_t> &out, uint8_t type, const std::vector<uint8_t> &data, bool last) {
    out.push_back(uint8_t((last ? 0x80 : 0) | type));
    out.push_back(uint8_t(data.size() >> 16));
    out.push_back(uint8_t(data.size() >> 8));
    out.push_back(uint8_t(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

}  // namespace

Result<void> write_flac(const std::string &path, const TagData &tags) {
    File f;
    if (!f.open(path, "rb")) return tag_error("cannot open audio file for tagging: " + path);
    const uint64_t fileSize = f.size();
    uint8_t magic[4];
    if (!f.read(magic, 4)) return tag_error("truncated FLAC file: " + path);

    // ── read the metadata blocks (skipping what a full rewrite drops, without reading it) ──
    std::vector<Block> kept;
    std::vector<uint8_t> oldVorbis;
    bool haveVorbis = false;
    uint64_t pos = 4;
    for (bool last = false; !last;) {
        uint8_t h[4];
        if (!f.read(h, 4)) return tag_error("truncated FLAC metadata: " + path);
        last = (h[0] & 0x80) != 0;
        const uint8_t type = h[0] & 0x7F;
        const size_t len = (size_t(h[1]) << 16) | (size_t(h[2]) << 8) | h[3];
        pos += 4;
        if (type == 127) return tag_error("invalid FLAC block type: " + path);
        if (pos + len > fileSize) return tag_error("FLAC metadata block runs past the end of the file: " + path);
        if (kept.empty() && type != kStreamInfo) return tag_error("FLAC file does not start with STREAMINFO: " + path);
        // What a rewrite discards: padding always; the old comment and pictures unless merging.
        bool skip = type == kPadding || (tags.clear_existing && (type == kVorbis || type == kPicture));
        std::vector<uint8_t> data;
        if (!skip) {
            data.resize(len);
            if (len && !f.read(data.data(), len)) return tag_error("truncated FLAC metadata: " + path);
            // merge mode with a new cover: the old front cover (type 3) is replaced, other pictures stay
            if (type == kPicture && tags.cover && len >= 4 &&
                ((uint32_t(data[0]) << 24) | (data[1] << 16) | (data[2] << 8) | data[3]) == 3)
                skip = true;
        } else if (!f.seek(pos + len)) {
            return tag_error("seek failed: " + path);
        }
        if (!skip) {
            if (type == kVorbis) { oldVorbis = std::move(data); haveVorbis = true; }
            else kept.push_back({type, std::move(data)});
        }
        pos += len;
    }
    const uint64_t metaEnd = pos;   // first byte of audio
    f.close();
    if (kept.empty()) return tag_error("FLAC file has no STREAMINFO: " + path);

    // ── the new Vorbis comment ──
    std::string vendor = "ArchiveEngine arc_tag";
    std::vector<std::string> entries;
    if (!tags.clear_existing && haveVorbis) {
        std::string oldVendor;
        if (parse_vorbis(oldVorbis, oldVendor, entries) && !oldVendor.empty()) vendor = oldVendor;
        else entries.clear();
    }
    for (const auto &[key, value] : tags.fields) {
        const std::string k = upper_ascii(key);
        if (!valid_key(k) || value.empty()) continue;
        entries.push_back(k + "=" + value);
    }
    std::vector<uint8_t> vc;
    put_le32(vc, (uint32_t)vendor.size());
    put_str(vc, vendor);
    put_le32(vc, (uint32_t)entries.size());
    for (const auto &e : entries) { put_le32(vc, (uint32_t)e.size()); put_str(vc, e); }
    if (vc.size() > kMaxBlock) return tag_error("Vorbis comment too large: " + path);

    std::vector<Block> blocks;
    blocks.push_back(std::move(kept.front()));
    for (size_t i = 1; i < kept.size(); ++i) blocks.push_back(std::move(kept[i]));
    blocks.push_back({kVorbis, std::move(vc)});
    if (tags.cover) {
        auto pic = build_picture(*tags.cover);
        if (pic.size() > kMaxBlock) return tag_error("cover art is larger than a FLAC block can hold (16 MB): " + path);
        blocks.push_back({kPicture, std::move(pic)});
    }

    uint64_t total = 4;
    for (const auto &b : blocks) total += 4 + b.data.size();

    // ── in place when the header area can hold it: the padding block absorbs the difference (it needs 4 bytes
    //    of its own header, so a gap of 1-3 bytes cannot be filled and forces a rewrite) ──
    std::vector<uint8_t> head = {'f', 'L', 'a', 'C'};
    const bool inPlace = total <= metaEnd && (metaEnd - total == 0 || metaEnd - total >= 4);
    uint64_t padBytes = 0;
    if (inPlace) padBytes = metaEnd - total >= 4 ? metaEnd - total - 4 : 0;
    const bool padded = inPlace ? metaEnd - total >= 4 : true;
    if (!inPlace) padBytes = kNewPadding;
    head.reserve((size_t)(total + 4 + padBytes));
    for (size_t i = 0; i < blocks.size(); ++i)
        append_block(head, blocks[i].type, blocks[i].data, !padded && i + 1 == blocks.size());
    if (padded) append_block(head, kPadding, std::vector<uint8_t>((size_t)padBytes, 0), true);

    return inPlace ? overwrite_head(path, head) : rewrite_with_head(path, head, metaEnd);
}

}  // namespace arc::tagimpl
