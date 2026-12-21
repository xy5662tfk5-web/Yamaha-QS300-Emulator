#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace qs300 {
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept;
std::uint32_t crc32(std::string_view data) noexcept;
std::uint32_t crc32(const std::vector<std::uint8_t>& data) noexcept;
}
