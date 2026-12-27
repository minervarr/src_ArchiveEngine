#pragma once
// SHA-256 (FIPS 180-4). Uses the CPU's SHA instructions when present (SHA-NI on x86-64, ARMv8 crypto on AArch64),
// otherwise portable C++; both give identical digests.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "arc/result.hh"

namespace arc {

class Sha256 {
public:
    Sha256();
    void update(const void* data, std::size_t n);
    void update(std::string_view s) { update(s.data(), s.size()); }
    std::array<std::uint8_t, 32> digest(); // finishes; the object must not be updated afterwards
    std::string hex();                     // digest() as 64 lowercase hexadecimal characters
private:
    std::uint32_t h_[8];
    std::uint8_t buf_[64];
    std::size_t used_ = 0;
    std::uint64_t total_ = 0;
};

std::array<std::uint8_t, 32> sha256(std::string_view data);
std::string sha256_hex(std::string_view data);
// Hash of a whole file, read in large chunks. Error{Io} if it cannot be opened or read.
Result<std::string> sha256_file_hex(const std::string& path);

} // namespace arc
