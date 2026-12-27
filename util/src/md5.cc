#include "arc/hash.hh"

#include <cstring>

#include "simd/kernels.hh"

namespace arc {

std::string to_hex(const std::uint8_t *bytes, std::size_t len) {
    static const char kHexChars[] = "0123456789abcdef";
    std::string s(len * 2, '\0');
    char* o = s.data();
    std::size_t i = 0;
    if (const auto fn = detail::kernels().hex_encode; fn && len >= 16) {
        i = fn(bytes, len, o);
        o += i * 2;
    }
    for (; i < len; ++i, o += 2) {
        o[0] = kHexChars[bytes[i] >> 4];
        o[1] = kHexChars[bytes[i] & 0x0F];
    }
    return s;
}

namespace {

// Per-round shift amounts (RFC 1321).
constexpr std::uint32_t kShift[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};

// Precomputed table: floor(2^32 * abs(sin(i + 1))).
constexpr std::uint32_t kSine[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a,
    0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
    0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
    0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8,
    0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
    0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
    0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
    0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
    0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};

inline std::uint32_t rotl(std::uint32_t x, std::uint32_t n) {
    return (x << n) | (x >> (32 - n));
}

// Message-word index of each of the 64 steps (RFC 1321): i, 5i+1, 3i+5, 7i, all mod 16. A table, so the
// loop pays neither the signed `% 16` nor the per-step round branch.
constexpr std::uint8_t kIndex[64] = {
    0, 1, 2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15,
    1, 6, 11, 0,  5,  10, 15, 4,  9,  14, 3,  8,  13, 2,  7,  12,
    5, 8, 11, 14, 1,  4,  7,  10, 13, 0,  3,  6,  9,  12, 15, 2,
    0, 7, 14, 5,  12, 3,  10, 1,  8,  15, 6,  13, 4,  11, 2,  9};

void process_block(const std::uint8_t *block, std::uint32_t state[4]) {
    std::uint32_t m[16];
    for (int i = 0; i < 16; ++i) {
        std::memcpy(&m[i], block + i * 4, 4); // little-endian load
    }

    std::uint32_t a = state[0], b = state[1], c = state[2], d = state[3];

    // One step: the same arithmetic as before, the round function f chosen by the loop it sits in.
#define ARC_MD5_STEP(F_EXPR, I)                                                      \
    do {                                                                             \
        const std::uint32_t f = (F_EXPR);                                            \
        const std::uint32_t tmp = d;                                                 \
        d = c;                                                                       \
        c = b;                                                                       \
        b = b + rotl(a + f + kSine[I] + m[kIndex[I]], kShift[I]);                    \
        a = tmp;                                                                     \
    } while (0)
    for (int i = 0; i < 16; ++i) ARC_MD5_STEP((b & c) | (~b & d), i);
    for (int i = 16; i < 32; ++i) ARC_MD5_STEP((d & b) | (~d & c), i);
    for (int i = 32; i < 48; ++i) ARC_MD5_STEP(b ^ c ^ d, i);
    for (int i = 48; i < 64; ++i) ARC_MD5_STEP(c ^ (b | ~d), i);
#undef ARC_MD5_STEP

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}

} // namespace

std::array<std::uint8_t, 16> md5(std::string_view input) {
    std::uint32_t state[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};

    const auto *data = reinterpret_cast<const std::uint8_t *>(input.data());
    std::size_t len = input.size();

    std::size_t full_blocks = len / 64;
    for (std::size_t i = 0; i < full_blocks; ++i) {
        process_block(data + i * 64, state);
    }

    // Final block(s): remaining bytes + 0x80 padding + 64-bit bit length.
    std::uint8_t tail[128] = {0};
    std::size_t rem = len - full_blocks * 64;
    std::memcpy(tail, data + full_blocks * 64, rem);
    tail[rem] = 0x80;

    std::size_t tail_len = (rem < 56) ? 64 : 128;
    std::uint64_t bit_len = static_cast<std::uint64_t>(len) * 8;
    std::memcpy(tail + tail_len - 8, &bit_len, 8); // little-endian store

    process_block(tail, state);
    if (tail_len == 128) {
        process_block(tail + 64, state);
    }

    std::array<std::uint8_t, 16> digest{};
    std::memcpy(digest.data(), state, 16);
    return digest;
}

void md5_many(const std::string_view* inputs, std::array<std::uint8_t, 16>* digests, std::size_t count) {
    // Below 4 inputs the lane setup costs more than it saves.
    if (count >= 4) {
        if (const auto fn = detail::kernels().md5_many) {
            fn(inputs, digests, count);
            return;
        }
    }
    for (std::size_t i = 0; i < count; ++i) digests[i] = md5(inputs[i]);
}

std::string md5_hex(std::string_view input) {
    auto digest = md5(input);
    return to_hex(digest.data(), digest.size());
}

} // namespace arc
