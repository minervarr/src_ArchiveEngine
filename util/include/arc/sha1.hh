#pragma once
// SHA-1 (FIPS 180-4), for the protocols and file formats that still name it (not for security). Same dispatch as
// sha256.hh: SHA-NI / ARMv8 crypto when present, portable C++ otherwise, identical digests.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "arc/result.hh"

namespace arc {

class Sha1 {
public:
    Sha1();
    void update(const void* data, std::size_t n);
    void update(std::string_view s) { update(s.data(), s.size()); }
    std::array<std::uint8_t, 20> digest();
    std::string hex(); // 40 lowercase hexadecimal characters
private:
    std::uint32_t h_[5];
    std::uint8_t buf_[64];
    std::size_t used_ = 0;
    std::uint64_t total_ = 0;
};

std::array<std::uint8_t, 20> sha1(std::string_view data);
std::string sha1_hex(std::string_view data);
Result<std::string> sha1_file_hex(const std::string& path);

} // namespace arc
