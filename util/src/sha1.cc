#include "arc/sha1.hh"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "arc/hash.hh"
#include "simd/kernels.hh"

namespace arc {

namespace {

inline std::uint32_t rotl(std::uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

void blocks_scalar(std::uint32_t h_[5], const std::uint8_t* p, std::size_t nblocks) {
    for (; nblocks; --nblocks, p += 64) {
        std::uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = (std::uint32_t(p[4 * i]) << 24) | (std::uint32_t(p[4 * i + 1]) << 16) | (std::uint32_t(p[4 * i + 2]) << 8) | p[4 * i + 3];
        for (int i = 16; i < 80; ++i) w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        std::uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4];
        for (int i = 0; i < 80; ++i) {
            std::uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdc; }
            else { f = b ^ c ^ d; k = 0xca62c1d6; }
            const std::uint32_t t = rotl(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rotl(b, 30); b = a; a = t;
        }
        h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d; h_[4] += e;
    }
}

} // namespace

Sha1::Sha1() {
    static const std::uint32_t init[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
    std::memcpy(h_, init, sizeof h_);
}

void Sha1::update(const void* data, std::size_t n) {
    const auto* p = static_cast<const std::uint8_t*>(data);
    total_ += n;
    const auto blocks = detail::kernels().sha1_blocks;
    auto run = [&](const std::uint8_t* q, std::size_t nb) {
        if (blocks) blocks(h_, q, nb);
        else blocks_scalar(h_, q, nb);
    };
    if (used_) {
        const std::size_t take = std::min<std::size_t>(64 - used_, n);
        std::memcpy(buf_ + used_, p, take);
        used_ += take; p += take; n -= take;
        if (used_ < 64) return;
        run(buf_, 1);
        used_ = 0;
    }
    if (n >= 64) {
        run(p, n / 64);
        p += n / 64 * 64;
        n %= 64;
    }
    if (n) { std::memcpy(buf_, p, n); used_ = n; }
}

std::array<std::uint8_t, 20> Sha1::digest() {
    const std::uint64_t bits = total_ * 8;
    std::uint8_t pad[72] = {0x80};
    const std::size_t padlen = (used_ < 56) ? 56 - used_ : 120 - used_;
    for (int i = 0; i < 8; ++i) pad[padlen + i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
    update(pad, padlen + 8);
    std::array<std::uint8_t, 20> out{};
    for (int i = 0; i < 5; ++i) {
        out[4 * i] = static_cast<std::uint8_t>(h_[i] >> 24);
        out[4 * i + 1] = static_cast<std::uint8_t>(h_[i] >> 16);
        out[4 * i + 2] = static_cast<std::uint8_t>(h_[i] >> 8);
        out[4 * i + 3] = static_cast<std::uint8_t>(h_[i]);
    }
    return out;
}

std::string Sha1::hex() {
    const auto d = digest();
    return to_hex(d.data(), d.size());
}

std::array<std::uint8_t, 20> sha1(std::string_view data) {
    Sha1 s;
    s.update(data);
    return s.digest();
}

std::string sha1_hex(std::string_view data) {
    Sha1 s;
    s.update(data);
    return s.hex();
}

Result<std::string> sha1_file_hex(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return Error{ErrorKind::Io, 0, "cannot open " + path};
    Sha1 s;
    std::vector<std::uint8_t> chunk(1 << 20);
    for (;;) {
        const std::size_t got = std::fread(chunk.data(), 1, chunk.size(), f);
        if (got) s.update(chunk.data(), got);
        if (got < chunk.size()) break;
    }
    const bool bad = std::ferror(f) != 0;
    std::fclose(f);
    if (bad) return Error{ErrorKind::Io, 0, "cannot read " + path};
    return s.hex();
}

} // namespace arc
