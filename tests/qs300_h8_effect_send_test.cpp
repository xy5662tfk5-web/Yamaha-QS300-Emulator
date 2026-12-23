#include "qs300/swp00_h8_effect_send.hpp"

#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
#define REQUIRE(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "H8 effect-send test failed at line %d\\n", __LINE__); \
        return EXIT_FAILURE; \
    } \
} while (false)
std::uint8_t reference_index(std::uint8_t send, std::uint8_t scale) {
    const auto product = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(send) * static_cast<std::uint16_t>(scale));
    const auto shifted = static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(product) << 1U);
    return static_cast<std::uint8_t>(shifted >> 8U);
}
}

int main() {
    std::vector<std::uint8_t> rom(0x80000U, 0U);
    for (std::size_t i = 0; i < 128U; ++i) {
        const auto attenuation = static_cast<std::uint8_t>(
            255U - (i * 255U) / 127U);
        rom[0x2E582U + i] = attenuation;
        rom[0x2E602U + i] = attenuation;
        rom[0x2F1C3U + i] = static_cast<std::uint8_t>((i * 3U) & 0x1FU);
    }
    qs300::Swp00H8EffectSendCalculator calculator;
    std::string error;
    REQUIRE(calculator.load_normalized_subcpu(rom, error));
    REQUIRE(calculator.ready() && calculator.dry_curve()[0] == 0xFFU &&
            calculator.wet_curve()[127] == 0U);

    qs300::Swp00H8EffectSendInput input{};
    input.dry_attenuation_index = 10U;
    input.reverb_scale = 50U;
    input.chorus_scale = 40U;
    input.variation_scale = 64U;
    input.note_reverb_send = 64U;
    input.note_chorus_send = 96U;
    input.note_variation_send = 32U;
    input.variation_correction_index = 5U;
    input.object_mode = 2U;
    input.global_mode_selector = 3U;
    input.global_send_mode = 0U;
    input.state_600373_is_zero = true;

    qs300::Swp00H8EffectSendOutput output{};
    REQUIRE(calculator.calculate(input, output, error));
    const auto rvIndex = reference_index(64U, 50U);
    const auto chIndex = reference_index(96U, 40U);
    const auto vaIndex = reference_index(32U, 64U);
    REQUIRE(output.reverb_curve_index == rvIndex && output.chorus_curve_index == chIndex &&
            output.variation_curve_index == vaIndex);
    const auto curveValue = [](std::uint8_t index) {
        return static_cast<std::uint8_t>(255U -
            (static_cast<unsigned>(index) * 255U) / 127U);
    };
    REQUIRE(output.dry_attenuation == curveValue(10U));
    REQUIRE(output.reverb_attenuation == curveValue(rvIndex));
    REQUIRE(output.chorus_attenuation == static_cast<std::uint8_t>(
        std::min<unsigned>(255U, static_cast<unsigned>(curveValue(chIndex)) + 15U)));
    REQUIRE(output.variation_attenuation == curveValue(vaIndex));
    REQUIRE(output.variation_correction == 15U);

    // Special mode uses ER6+0x14 directly. Variation correction is independent
    // and obeys the three H8 state tests.
    input.global_send_mode = 1U;
    input.variation_scale = 72U;
    input.state_600372_is_zero = true;
    input.state_600373_is_zero = false;
    REQUIRE(calculator.calculate(input, output, error));
    REQUIRE(output.variation_curve_index == 72U);
    REQUIRE(output.variation_attenuation == static_cast<std::uint8_t>(
        std::min<unsigned>(255U, static_cast<unsigned>(curveValue(72U)) + 15U)));

    input.object_mode = 1U;
    REQUIRE(calculator.calculate(input, output, error));
    REQUIRE(output.variation_attenuation == curveValue(72U));

    input.object_mode = 2U;
    input.state_600373_is_zero = false;
    input.force_dry_mute = true;
    REQUIRE(calculator.calculate(input, output, error));
    REQUIRE(output.chorus_attenuation == curveValue(chIndex));
    REQUIRE(output.dry_attenuation == 0xFFU);

    auto saturatedRom = rom;
    saturatedRom[0x2F1C3U + 127U] = 0xFFU;
    qs300::Swp00H8EffectSendCalculator saturated;
    REQUIRE(saturated.load_normalized_subcpu(saturatedRom, error));
    input.variation_correction_index = 127U;
    input.state_600372_is_zero = true;
    REQUIRE(saturated.calculate(input, output, error));
    REQUIRE(output.variation_attenuation == 0xFFU);

    auto malformed = rom;
    malformed[0x2E602U + 10U] = 0xFFU;
    qs300::Swp00H8EffectSendCalculator rejected;
    REQUIRE(!rejected.load_normalized_subcpu(malformed, error));
    REQUIRE(!rejected.ready() && !error.empty());
    return EXIT_SUCCESS;
}
