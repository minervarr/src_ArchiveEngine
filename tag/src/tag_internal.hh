#pragma once
// Internal helpers of arc_tag: small file I/O and the per-format writers. Not installed.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "arc/tag.hh"

namespace arc::tagimpl {

inline Error tag_error(std::string message) { return Error{ErrorKind::Tagging, 0, std::move(message)}; }
inline Error io_error(std::string message) { return Error{ErrorKind::Io, 0, std::move(message)}; }

// A FILE* that closes itself.
struct File {
    std::FILE *f = nullptr;
    File() = default;
    File(const File &) = delete;
    File &operator=(const File &) = delete;
    ~File() { close(); }
    bool open(const std::string &path, const char *mode);
    void close() { if (f) { std::fclose(f); f = nullptr; } }
    uint64_t size();                       // bytes, 0 on failure; leaves the position at 0
    bool seek(uint64_t pos);
    bool read(void *dst, size_t n) { return std::fread(dst, 1, n, f) == n; }
    bool write(const void *src, size_t n) { return std::fwrite(src, 1, n, f) == n; }
};

// Copies [from, end of `in`) to `out` through one large buffer.
bool copy_tail(File &in, uint64_t from, File &out);

// Writes `head` followed by the tail of `path` starting at `tailFrom` into a sibling temporary file and
// atomically renames it over `path`. The original is left untouched on any failure.
Result<void> rewrite_with_head(const std::string &path, const std::vector<uint8_t> &head, uint64_t tailFrom);

// Overwrites the first head.size() bytes of `path` (the caller guarantees the old header was exactly that long).
Result<void> overwrite_head(const std::string &path, const std::vector<uint8_t> &head);

inline void put_be32(std::vector<uint8_t> &v, uint32_t x) {
    v.push_back(uint8_t(x >> 24)); v.push_back(uint8_t(x >> 16)); v.push_back(uint8_t(x >> 8)); v.push_back(uint8_t(x));
}
inline void put_le32(std::vector<uint8_t> &v, uint32_t x) {
    v.push_back(uint8_t(x)); v.push_back(uint8_t(x >> 8)); v.push_back(uint8_t(x >> 16)); v.push_back(uint8_t(x >> 24));
}
inline void put_str(std::vector<uint8_t> &v, const std::string &s) { v.insert(v.end(), s.begin(), s.end()); }

// Width, height and colour depth of a JPEG or PNG; false for anything else (the picture is still embedded).
struct ImageInfo { uint32_t width = 0, height = 0, depth = 0; };
bool image_info(const std::vector<uint8_t> &data, ImageInfo &out);

std::string upper_ascii(std::string s);

Result<void> write_flac(const std::string &path, const TagData &tags);
Result<void> write_id3(const std::string &path, const TagData &tags);

}  // namespace arc::tagimpl
