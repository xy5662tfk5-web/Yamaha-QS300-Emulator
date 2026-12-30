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


bool Swp00H8PitchKeyScale::load(const FirmwareRomSet& firmware,
                                std::string& error) {
    clear();
    if (!firmware.ready()) {
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), error);
}

bool Swp00H8PitchKeyScale::load_normalized_subcpu(
    const std::vector<std::uint8_t>& normalized_sub_cpu,
    std::string& error) {
    clear();
    error.clear();
    constexpr std::size_t expected_rom_bytes = 0x80000U;
    if (normalized_sub_cpu.size() != expected_rom_bytes) {
        error = "QS300 normalized SubCPU ROM must be exactly 512 KiB";
        return false;
    }

    Swp00H8PitchKeyScaleTable positive{};
    Swp00H8PitchKeyScaleTable negative{};
    for (std::size_t i = 0; i < positive.size(); ++i) {
        const auto positive_offset = kPositiveTableOffset + i * 2U;
        const auto negative_offset = kNegativeTableOffset + i * 2U;
        positive[i] = static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(normalized_sub_cpu[positive_offset]) << 8U) |
            static_cast<std::uint16_t>(normalized_sub_cpu[positive_offset + 1U]));
        negative[i] = static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(normalized_sub_cpu[negative_offset]) << 8U) |
            static_cast<std::uint16_t>(normalized_sub_cpu[negative_offset + 1U]));
        if (i != 0U &&
            (positive[i] > positive[i - 1U] || negative[i] > negative[i - 1U])) {
            error = "QS300 H8 pitch-key coefficient tables are not monotone at index " +
                    std::to_string(i);
            return false;
        }
    }

    // Endpoints are part of the independently audited SubCPU table image.
    // FirmwareRomSet supplies the stronger raw-chip fingerprint validation.
    if (positive.front() != 0xE019U || positive.back() != 0x0039U ||
        negative.front() != 0xFFFFU || negative.back() != 0x0039U) {
        error = "QS300 H8 pitch-key coefficient table endpoint validation failed";
        return false;
    }

    m_positive = positive;
    m_negative = negative;
    m_ready = true;
    return true;
}

void Swp00H8PitchKeyScale::clear() noexcept {
    m_ready = false;
    m_positive.fill(0U);
    m_negative.fill(0U);
}

bool Swp00H8PitchKeyScale::apply(
    std::int16_t pitch_input, std::uint8_t midi_key,
    std::uint8_t global_mode, std::int16_t& result) const noexcept {
    result = 0;
    if (!m_ready || midi_key > 127U)
        return false;
    const auto lookup_key = global_mode == 1U ? kGlobalModeKey : midi_key;
    result = apply_with_tables(pitch_input, lookup_key, m_positive, m_negative);
    return true;
}

std::int16_t Swp00H8PitchKeyScale::part_detune_input_word(
    std::uint8_t detune_msb, std::uint8_t detune_lsb) noexcept {
    const auto signed_detune_lsb = detune_lsb < 0x80U
        ? static_cast<std::int16_t>(detune_lsb)
        : static_cast<std::int16_t>(static_cast<std::int16_t>(detune_lsb) - 0x100);
    const auto shifted_detune_lsb =
        static_cast<std::int16_t>(signed_detune_lsb * 16);
    const auto detune_msb_word = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(detune_msb) << 8U);
    const auto bits = static_cast<std::uint16_t>(
        detune_msb_word + static_cast<std::uint16_t>(shifted_detune_lsb) + 0xF800U);
    std::int16_t result{};
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

std::int16_t Swp00H8PitchKeyScale::part_detune_input_byte(
    std::uint8_t field9, std::uint8_t field10) noexcept {
    // 0x0B324 reads the same Part Detune bytes, but performs four SHLL.B
    // operations on R0L, so the low byte wraps instead of sign-extending.
    const auto shifted_low_byte = static_cast<std::uint8_t>(
        static_cast<std::uint16_t>(field10) << 4U);
    const auto packed = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(field9) << 8U) |
        static_cast<std::uint16_t>(shifted_low_byte));
    const auto bits = static_cast<std::uint16_t>(packed + 0xF800U);
    std::int16_t result{};
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

std::int16_t Swp00H8PitchKeyScale::apply_with_tables(
    std::int16_t pitch_input, std::uint8_t lookup_key,
    const Swp00H8PitchKeyScaleTable& positive,
    const Swp00H8PitchKeyScaleTable& negative) noexcept {
    // MULXU.W produces an unsigned 32-bit product. The H8 negative branch
    // first negates the 16-bit input, multiplies, then NEG.L's the product.
    const auto input_bits = static_cast<std::uint16_t>(pitch_input);
    const auto magnitude = pitch_input < 0
        ? static_cast<std::uint16_t>(0U - static_cast<std::uint32_t>(input_bits))
        : input_bits;
    const auto coefficient = pitch_input < 0
        ? negative[lookup_key]
        : positive[lookup_key];
    auto product = static_cast<std::uint32_t>(magnitude) *
                   static_cast<std::uint32_t>(coefficient);
    if (pitch_input < 0)
        product = 0U - product;

    // MOV.W E0,R0 returns the high 16 bits of ER0 after MULXU.W / NEG.L.
    const auto high_word = static_cast<std::uint16_t>(product >> 16U);
    std::int16_t result{};
    std::memcpy(&result, &high_word, sizeof(result));
    return result;
}

} // namespace qs300
