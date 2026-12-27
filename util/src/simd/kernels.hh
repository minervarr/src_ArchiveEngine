#pragma once
// Internal: the table of accelerated kernels. A null entry means "no accelerated version at this level": the caller
// uses the scalar code. Not installed, not part of the public API.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "arc/cpu.hh"

namespace arc::detail {

struct Kernels {
    // Encode whole 3-byte groups from `in` (n bytes available). Returns the input bytes consumed (multiple of 3,
    // possibly 0); writes 4/3 of that to `out`. Never reads or writes outside in[0,n) / out[0, 4*consumed/3).
    std::size_t (*b64_encode)(const std::uint8_t* in, std::size_t n, char* out);
    // Decode 32/64-character blocks made only of alphabet characters. Stops at the first block that holds anything
    // else (whitespace, '=', invalid) or at the tail. Returns the characters consumed (multiple of 4); writes 3/4 of
    // that to `out`.
    std::size_t (*b64_decode)(const std::uint8_t* in, std::size_t n, std::uint8_t* out);
    // Lowercase hex of the first k bytes, k = returned count (multiple of 16 or 32); writes 2k chars.
    std::size_t (*hex_encode)(const std::uint8_t* in, std::size_t n, char* out);
    // Copy n bytes replacing the characters that are invalid in a file name by '_'; returns bytes processed.
    std::size_t (*sanitize)(const char* in, std::size_t n, char* out);
    // MD5 of `count` independent inputs, many lanes at once.
    void (*md5_many)(const std::string_view* in, std::array<std::uint8_t, 16>* out, std::size_t count);
    // Compress `nblocks` consecutive 64-byte blocks into the hash state (hardware SHA instructions).
    void (*sha256_blocks)(std::uint32_t state[8], const std::uint8_t* data, std::size_t nblocks);
    void (*sha1_blocks)(std::uint32_t state[5], const std::uint8_t* data, std::size_t nblocks);
};

// SHA-256 round constants (defined in sha256.cc, shared with the hardware kernels).
const std::uint32_t* sha256_k();

// Merged table for the active ISA (entries of lower levels are inherited).
const Kernels& kernels();

// Per-ISA tables, defined in the per-ISA translation units (empty tables when the build is for another CPU).
extern const Kernels kKernelsAvx2;
extern const Kernels kKernelsAvx512;
extern const Kernels kKernelsNeon;
// SHA kernels live apart: the instructions are a separate CPU feature (SHA-NI; ARMv8 SHA1/SHA2), not part of an ISA level.
extern const Kernels kKernelsX86Sha;
extern const Kernels kKernelsNeonSha;

// Whether the table was compiled in (CPU feature test is separate).
bool avx2_compiled();
bool avx512_compiled();
bool neon_compiled();
bool x86_sha_compiled();
bool neon_sha_compiled();

} // namespace arc::detail
