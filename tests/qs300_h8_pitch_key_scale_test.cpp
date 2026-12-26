#include "qs300/swp00_h8_pitch.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
void put_be16(std::vector<std::uint8_t>& bytes, std::size_t offset,
              std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value >> 8U);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value & 0xFFU);
}
}

int main() {
    using namespace qs300;
    Swp00H8PitchKeyScaleTable positive{};
    Swp00H8PitchKeyScaleTable negative{};
    positive.fill(0x8000U);
    negative.fill(0xC000U);
    positive[5U] = 0x1000U;
    positive[69U] = 0x4000U;
    negative[69U] = 0x2000U;
    positive[127U] = 0xFFFFU;
    negative[127U] = 0xFFFFU;

    // H8 MULXU.W returns the high half of the 32-bit coefficient product.
    if (Swp00H8PitchKeyScale::apply_with_tables(
            0x4000, 12U, positive, negative) != 0x2000)
        return EXIT_FAILURE;
    if (Swp00H8PitchKeyScale::apply_with_tables(
            static_cast<std::int16_t>(-16384), 12U, positive, negative) != -0x3000)
        return EXIT_FAILURE;

    // NEG.L before MOV.W E0,R0 preserves high-word floor-like rounding.
    if (Swp00H8PitchKeyScale::apply_with_tables(
            -1, 12U, positive, negative) != -1)
        return EXIT_FAILURE;
    if (Swp00H8PitchKeyScale::apply_with_tables(
            static_cast<std::int16_t>(-32768), 12U, positive, negative) != -24576)
        return EXIT_FAILURE;
    if (Swp00H8PitchKeyScale::apply_with_tables(
            32767, 127U, positive, negative) != 32766)
        return EXIT_FAILURE;

    // Global mode 1 uses fixed table index 0x45, ignoring the incoming key.
    const auto forced = Swp00H8PitchKeyScale::apply_with_tables(
        0x4000, 69U, positive, negative);
    const auto other_key = Swp00H8PitchKeyScale::apply_with_tables(
        0x4000, 5U, positive, negative);
    if (forced != 0x1000 || other_key != 0x0400)
        return EXIT_FAILURE;
    if (Swp00H8PitchKeyScale::apply_with_tables(
            -0x4000, 69U, positive, negative) != -0x0800)
        return EXIT_FAILURE;

    // The 0x0BA0A path reads Multipart Part Detune (+9/+0A).
    // Its default 08 00 must center to zero; the LSB is sign-extended.
    if (Swp00H8PitchKeyScale::part_detune_input_word(0U, 0U) != -2048 ||
        Swp00H8PitchKeyScale::part_detune_input_word(0U, 1U) != -2032 ||
        Swp00H8PitchKeyScale::part_detune_input_word(0U, 0xFFU) != -2064 ||
        Swp00H8PitchKeyScale::part_detune_input_word(1U, 1U) != -1776 ||
        Swp00H8PitchKeyScale::part_detune_input_word(8U, 0U) != 0 ||
        Swp00H8PitchKeyScale::part_detune_input_word(0x88U, 0U) != -32768)
        return EXIT_FAILURE;

    // At MIDI key 69 the ROM coefficients are 0x063A positive and
    // 0x0659 negative: +/-12.8 Hz around A4 becomes +49/-51 cents.
    // The same Hz delta is much larger at low keys and smaller at high keys.
    Swp00H8PitchKeyScaleTable detune_positive{};
    Swp00H8PitchKeyScaleTable detune_negative{};
    detune_positive.fill(0x0039U);
    detune_negative.fill(0x0039U);
    detune_positive[0U]=0xE019U;
    detune_negative[0U]=0xFFFFU;
    for (std::size_t key = 1U; key <= 69U; ++key) {
        detune_positive[key]=0x063AU;
        detune_negative[key]=0x0659U;
    }
    detune_positive[127U]=0x0039U;
    detune_negative[127U]=0x0039U;
    if (Swp00H8PitchKeyScale::apply_with_tables(
            2048,69U,detune_positive,detune_negative)!=49 ||
        Swp00H8PitchKeyScale::apply_with_tables(
            -2048,69U,detune_positive,detune_negative)!=-51 ||
        Swp00H8PitchKeyScale::apply_with_tables(
            2048,0U,detune_positive,detune_negative)!=1792 ||
        Swp00H8PitchKeyScale::apply_with_tables(
            2048,127U,detune_positive,detune_negative)!=1)
        return EXIT_FAILURE;

    // The alternate 0x0B324 Part Detune path shifts the low byte with
    // SHLL.B, so its four-bit shift wraps modulo 8 bits.
    if (Swp00H8PitchKeyScale::part_detune_input_byte(0U, 0U) != -2048 ||
        Swp00H8PitchKeyScale::part_detune_input_byte(0U, 1U) != -2032 ||
        Swp00H8PitchKeyScale::part_detune_input_byte(0U, 0x0FU) != -1808 ||
        Swp00H8PitchKeyScale::part_detune_input_byte(0U, 0x10U) != -2048 ||
        Swp00H8PitchKeyScale::part_detune_input_byte(8U, 0U) != 0 ||
        Swp00H8PitchKeyScale::part_detune_input_byte(0x88U, 0U) != -32768)
        return EXIT_FAILURE;

    // Synthetic but structurally valid normalized ROM image: exercise the
    // BE16 reader, endpoint/order validation and loaded runtime selection.
    std::vector<std::uint8_t> normalized(0x80000U, 0U);
    for (std::size_t i = 0; i < 128U; ++i) {
        const auto p = static_cast<std::uint16_t>(
            0xE019U - (static_cast<std::uint32_t>(0xE019U - 0x0039U) * i) / 127U);
        const auto n = static_cast<std::uint16_t>(
            0xFFFFU - (static_cast<std::uint32_t>(0xFFFFU - 0x0039U) * i) / 127U);
        put_be16(normalized, Swp00H8PitchKeyScale::kPositiveTableOffset + i * 2U, p);
        put_be16(normalized, Swp00H8PitchKeyScale::kNegativeTableOffset + i * 2U, n);
    }
    Swp00H8PitchKeyScale loaded;
    std::string error;
    if (!loaded.load_normalized_subcpu(normalized, error) || !loaded.ready() ||
        loaded.positive_table().front() != 0xE019U ||
        loaded.positive_table().back() != 0x0039U ||
        loaded.negative_table().front() != 0xFFFFU ||
        loaded.negative_table().back() != 0x0039U)
        return EXIT_FAILURE;

    std::int16_t loaded_result = 0;
    if (!loaded.apply(0x4000, 5U, 0U, loaded_result) ||
        loaded_result != Swp00H8PitchKeyScale::apply_with_tables(
            0x4000, 5U, loaded.positive_table(), loaded.negative_table()))
        return EXIT_FAILURE;
    if (!loaded.apply(0x4000, 5U, 1U, loaded_result) ||
        loaded_result != Swp00H8PitchKeyScale::apply_with_tables(
            0x4000, 69U, loaded.positive_table(), loaded.negative_table()))
        return EXIT_FAILURE;
    if (loaded.apply(0x4000, 128U, 0U, loaded_result))
        return EXIT_FAILURE;

    // A bad byte count and a non-monotone coefficient table must be rejected.
    auto malformed_size = normalized;
    malformed_size.pop_back();
    if (loaded.load_normalized_subcpu(malformed_size, error) || loaded.ready())
        return EXIT_FAILURE;
    auto malformed_table = normalized;
    put_be16(malformed_table, Swp00H8PitchKeyScale::kNegativeTableOffset + 18U, 0xFFFFU);
    if (loaded.load_normalized_subcpu(malformed_table, error) || loaded.ready())
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
