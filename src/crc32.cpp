#include "qs300/crc32.hpp"

namespace qs300 {
std::uint32_t crc32(const std::uint8_t* data, std::size_t size) noexcept {
    std::uint32_t value = 0xFFFFFFFFU;
    for (std::size_t i = 0; i < size; ++i) {
        value ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            const std::uint32_t mask = 0U - (value & 1U);
            value = (value >> 1U) ^ (0xEDB88320U & mask);
        }
    }
    return value ^ 0xFFFFFFFFU;
}

std::uint32_t crc32(std::string_view data) noexcept {
    return crc32(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
}

std::uint32_t crc32(const std::vector<std::uint8_t>& data) noexcept {
    return crc32(data.data(), data.size());
}
}
