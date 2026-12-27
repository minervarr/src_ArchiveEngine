#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace arc {

// Converts bytes to a lowercase hexadecimal string.
std::string to_hex(const std::uint8_t *bytes, std::size_t len);

// Computes the MD5 digest of the input (self-contained, RFC 1321).
std::array<std::uint8_t, 16> md5(std::string_view input);

// MD5 of many independent inputs: digests[i] = md5(inputs[i]) for i in [0, count). Byte-identical to calling md5() in a
// loop, but on AVX2 / AVX-512 / NEON it hashes 8 / 16 / 4 inputs at once (multi-buffer), several times faster when
// there are many inputs. A single md5() cannot be vectorised: the algorithm is serial.
void md5_many(const std::string_view* inputs, std::array<std::uint8_t, 16>* digests, std::size_t count);

// Convenience: lowercase hex string of the MD5 digest.
std::string md5_hex(std::string_view input);

} // namespace arc
