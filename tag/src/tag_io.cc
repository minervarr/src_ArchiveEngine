#include "tag_internal.hh"

#include <cerrno>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace arc::tagimpl {

namespace fs = std::filesystem;

bool File::open(const std::string &path, const char *mode) {
    close();
#ifdef _WIN32
    // UTF-8 path -> UTF-16, so non-ASCII names work.
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w((size_t)(n > 0 ? n : 1), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w.data(), n);
    std::wstring m;
    for (const char *p = mode; *p; ++p) m.push_back((wchar_t)*p);
    f = _wfopen(w.c_str(), m.c_str());
#else
    f = std::fopen(path.c_str(), mode);
#endif
    return f != nullptr;
}

#if defined(_WIN32)
#define ARC_FSEEK _fseeki64
#define ARC_FTELL _ftelli64
#else
#define ARC_FSEEK fseeko
#define ARC_FTELL ftello
#endif

uint64_t File::size() {
    if (ARC_FSEEK(f, 0, SEEK_END) != 0) return 0;
    const auto n = ARC_FTELL(f);
    ARC_FSEEK(f, 0, SEEK_SET);
    return n < 0 ? 0 : (uint64_t)n;
}

bool File::seek(uint64_t pos) { return ARC_FSEEK(f, (decltype(ARC_FTELL(f)))pos, SEEK_SET) == 0; }

bool copy_tail(File &in, uint64_t from, File &out) {
    if (!in.seek(from)) return false;
    std::vector<uint8_t> buf(1u << 20);
    for (;;) {
        const size_t n = std::fread(buf.data(), 1, buf.size(), in.f);
        if (n > 0 && !out.write(buf.data(), n)) return false;
        if (n < buf.size()) return !std::ferror(in.f);
    }
}

Result<void> rewrite_with_head(const std::string &path, const std::vector<uint8_t> &head, uint64_t tailFrom) {
    const std::string tmp = path + ".arc_tag.tmp";
    {
        File in, out;
        if (!in.open(path, "rb")) return io_error("cannot open " + path);
        if (!out.open(tmp, "wb")) return io_error("cannot create " + tmp);
        if (!out.write(head.data(), head.size()) || !copy_tail(in, tailFrom, out) || std::fflush(out.f) != 0) {
            out.close();
            std::error_code ec;
            fs::remove(fs::u8path(tmp), ec);
            return io_error("cannot write " + tmp);
        }
    }
    std::error_code ec;
    // Keep the original's permission bits: the temporary file was created with the process defaults.
    const auto st = fs::status(fs::u8path(path), ec);
    if (!ec) fs::permissions(fs::u8path(tmp), st.permissions(), ec);
    ec.clear();
    fs::rename(fs::u8path(tmp), fs::u8path(path), ec);
    if (ec) {
        std::error_code ignore;
        fs::remove(fs::u8path(tmp), ignore);
        return io_error("cannot replace " + path + ": " + ec.message());
    }
    return {};
}

Result<void> overwrite_head(const std::string &path, const std::vector<uint8_t> &head) {
    File f;
    if (!f.open(path, "r+b")) return io_error("cannot open " + path + " for writing");
    if (!f.write(head.data(), head.size()) || std::fflush(f.f) != 0) return io_error("short write to " + path);
    return {};
}

std::string upper_ascii(std::string s) {
    for (char &c : s) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

bool image_info(const std::vector<uint8_t> &d, ImageInfo &out) {
    auto be32 = [&](size_t i) { return (uint32_t(d[i]) << 24) | (uint32_t(d[i + 1]) << 16) | (uint32_t(d[i + 2]) << 8) | d[i + 3]; };
    // PNG: signature, then the IHDR chunk (width, height, bit depth, colour type).
    if (d.size() >= 29 && d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G') {
        out.width = be32(16);
        out.height = be32(20);
        const unsigned bits = d[24];
        static const unsigned channels[7] = {1, 0, 3, 1, 2, 0, 4};
        const unsigned ct = d[25];
        out.depth = ct < 7 ? bits * channels[ct] : bits;
        return true;
    }
    // JPEG: walk the marker segments to the first start-of-frame.
    if (d.size() >= 4 && d[0] == 0xFF && d[1] == 0xD8) {
        size_t i = 2;
        while (i + 4 <= d.size()) {
            if (d[i] != 0xFF) { ++i; continue; }
            const uint8_t m = d[i + 1];
            if (m == 0xFF) { ++i; continue; }
            if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) { i += 2; continue; }
            const size_t len = (size_t(d[i + 2]) << 8) | d[i + 3];
            const bool sof = m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC;
            if (sof && i + 10 <= d.size()) {
                out.height = (uint32_t(d[i + 5]) << 8) | d[i + 6];
                out.width = (uint32_t(d[i + 7]) << 8) | d[i + 8];
                out.depth = unsigned(d[i + 4]) * d[i + 9];
                return true;
            }
            if (len < 2) return false;
            i += 2 + len;
        }
    }
    return false;
}

}  // namespace arc::tagimpl
