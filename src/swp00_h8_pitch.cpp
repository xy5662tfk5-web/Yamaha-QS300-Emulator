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
    if (wheel_delta >= 0x1FFE)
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

std::uint16_t swp00_h8_pitch_word_from_cents(
    std::int16_t cents, std::uint8_t mode_flags,
    const Swp00H8PitchCurve& curve) noexcept {
    // H8 routine 0x09B14 divides cents by 1200. For positive values it
    // stores quotient+1 and indexes the descending curve at 1200-remainder;
    // for negative values it stores -quotient and indexes by abs remainder.
    const auto signed_cents = static_cast<std::int32_t>(cents);
    const auto magnitude = static_cast<std::uint32_t>(
        signed_cents < 0 ? -signed_cents : signed_cents);
    const auto quotient = static_cast<std::int32_t>(magnitude / 1200U);
    const auto remainder = static_cast<std::uint16_t>(magnitude % 1200U);

    std::int32_t exponent = 0;
    std::size_t curve_index = 0;
    if (signed_cents < 0) {
        exponent = -quotient;
        curve_index = remainder;
    } else {
        exponent = quotient + 1;
        curve_index = static_cast<std::size_t>(1200U - remainder);
    }

    auto mantissa = curve[curve_index];
    // At 0x09B42..0x09B52 the H8 code repeatedly shifts the mantissa
    // right while the exponent is below -8, then bypasses the high clamp.
    while (exponent < -8) {
        mantissa = static_cast<std::uint16_t>(mantissa >> 1U);
        ++exponent;
    }

    // 0x09B54 tests R2L & 0xC0. The special mode clamps exponents >=4
    // to 3; otherwise values >8 are clamped to 7. Exponent 8 is retained.
    if ((mode_flags & 0xC0U) == 0xC0U) {
        if (exponent >= 4)
            exponent = 3;
    } else if (exponent > 8) {
        exponent = 7;
    }

    const auto exponent_nibble = static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(exponent) & 0x0FU);
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(exponent_nibble << 12U) | mantissa);
}

} // namespace qs300
