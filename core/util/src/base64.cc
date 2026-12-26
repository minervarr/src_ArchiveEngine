#include "arc/base64.hh"

#include <array>
#include <cctype>
#include <cstdint>

namespace arc {

namespace {

constexpr char kAlphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::array<std::int8_t, 256> build_reverse_table() {
    std::array<std::int8_t, 256> table{};
    table.fill(-1);
    for (int i = 0; i < 64; ++i) {
        table[static_cast<unsigned char>(kAlphabet[i])] = static_cast<std::int8_t>(i);
    }
    return table;
}

} // namespace

std::string base64_encode(std::string_view input) {
    const std::size_t full = input.size() / 3;
    const std::size_t rem = input.size() - full * 3;
    std::string out((input.size() + 2) / 3 * 4, '=');
    char* o = out.data();
    const unsigned char* in = reinterpret_cast<const unsigned char*>(input.data());

    // Whole groups: four table lookups written straight into the output (no push_back, no capacity checks).
    for (std::size_t g = 0; g < full; ++g, in += 3, o += 4) {
        const std::uint32_t n = (static_cast<std::uint32_t>(in[0]) << 16) |
                                (static_cast<std::uint32_t>(in[1]) << 8) | in[2];
        o[0] = kAlphabet[(n >> 18) & 63];
        o[1] = kAlphabet[(n >> 12) & 63];
        o[2] = kAlphabet[(n >> 6) & 63];
        o[3] = kAlphabet[n & 63];
    }
    if (rem == 1) {
        const std::uint32_t n = static_cast<std::uint32_t>(in[0]) << 16;
        o[0] = kAlphabet[(n >> 18) & 63];
        o[1] = kAlphabet[(n >> 12) & 63];  // o[2], o[3] stay '='
    } else if (rem == 2) {
        const std::uint32_t n = (static_cast<std::uint32_t>(in[0]) << 16) | (static_cast<std::uint32_t>(in[1]) << 8);
        o[0] = kAlphabet[(n >> 18) & 63];
        o[1] = kAlphabet[(n >> 12) & 63];
        o[2] = kAlphabet[(n >> 6) & 63];      // o[3] stays '='
    }
    return out;
}

std::optional<std::string> base64_decode(std::string_view input) {
    static const std::array<std::int8_t, 256> kReverse = build_reverse_table();

    std::string out;
    out.reserve(input.size() / 4 * 3 + 3);

    const unsigned char* in = reinterpret_cast<const unsigned char*>(input.data());
    const std::size_t n = input.size();
    std::uint32_t buffer = 0;
    int bits = 0;
    std::size_t i = 0;
    while (i < n) {
        // Fast path, only at a byte boundary (bits == 0): four valid alphabet characters give three bytes. A space,
        // '=' or invalid character has table value -1 and sends the group to the character-by-character path below,
        // which is the original algorithm, so every input decodes exactly as before.
        if (bits == 0 && i + 4 <= n) {
            const int a = kReverse[in[i]], b = kReverse[in[i + 1]], c = kReverse[in[i + 2]], d = kReverse[in[i + 3]];
            if ((a | b | c | d) >= 0) {
                const std::uint32_t v = (static_cast<std::uint32_t>(a) << 18) | (static_cast<std::uint32_t>(b) << 12) |
                                        (static_cast<std::uint32_t>(c) << 6) | static_cast<std::uint32_t>(d);
                const char t[3] = {static_cast<char>(v >> 16), static_cast<char>(v >> 8), static_cast<char>(v)};
                out.append(t, 3);
                i += 4;
                continue;
            }
        }
        const unsigned char ch = in[i++];
        if (std::isspace(ch)) continue;
        if (ch == '=') break; // padding: remaining chars are ignored
        const std::int8_t v = kReverse[ch];
        if (v < 0) return std::nullopt;
        buffer = (buffer << 6) | static_cast<std::uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buffer >> bits) & 0xFF));
        }
    }
    return out;
}

} // namespace arc
