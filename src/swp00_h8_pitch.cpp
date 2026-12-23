#include "qs300/swp00_h8_pitch.hpp"

#include <algorithm>
#include <cstring>

namespace qs300 {

std::int16_t swp00_h8_pitch_bend_cents(std::uint8_t sensitivity_code,
                                       std::uint16_t pitch_wheel) noexcept {
    // SubCPU routine 0x09A6E:
    //   range = (part[0x23] - 0x40) * 0x0320
    //   wheel = part[0x78] - 0x2000
    //   positive wheel endpoint is normalized to +0x2000
    //   cents = high_word(signed16(range) * signed16(wheel))
    const auto range_delta = static_cast<std::int32_t>(sensitivity_code) - 0x40;
    const auto range_product = static_cast<std::uint16_t>(range_delta * 0x0320);
    std::int16_t signed_range_product{};
    std::memcpy(&signed_range_product, &range_product, sizeof(signed_range_product));

    const auto wheel = std::min<std::uint16_t>(pitch_wheel, 0x3FFFU);
    auto wheel_delta = static_cast<std::int32_t>(wheel) - 0x2000;
    if (wheel_delta >= 0x1FFEU)
        wheel_delta = 0x2000;

    const auto product = static_cast<std::int32_t>(signed_range_product) * wheel_delta;
    const auto high_word = static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(product) >> 16U);
    std::int16_t result{};
    std::memcpy(&result, &high_word, sizeof(result));
    return result;
}

std::uint8_t swp00_h8_pitch_bend_sensitivity_code(
    std::uint8_t semitones) noexcept {
    const auto bounded = std::min<std::uint8_t>(semitones, 24U);
    return static_cast<std::uint8_t>(0x40U + bounded);
}

} // namespace qs300
