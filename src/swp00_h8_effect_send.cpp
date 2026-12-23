#include "qs300/swp00_h8_effect_send.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace qs300 {
namespace {
bool range_ok(std::size_t size, std::size_t offset, std::size_t bytes) noexcept {
    return offset <= size && bytes <= size - offset;
}

bool monotonic_nonincreasing(const std::array<std::uint8_t,
    Swp00H8EffectSendCalculator::kCurveSize>& curve) noexcept {
    for (std::size_t i = 1; i < curve.size(); ++i)
        if (curve[i] > curve[i - 1U]) return false;
    return true;
}
} // namespace

bool Swp00H8EffectSendCalculator::load(const FirmwareRomSet& firmware, std::string& error) {
    if (!firmware.ready()) {
        clear();
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), error);
}

bool Swp00H8EffectSendCalculator::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom, std::string& error) {
    clear();
    error.clear();
    if (rom.size() != kRomBytes) {
        error = "Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    if (!range_ok(rom.size(), kDryCurveAddress, kCurveSize) ||
        !range_ok(rom.size(), kWetCurveAddress, kCurveSize) ||
        !range_ok(rom.size(), kVariationCorrectionAddress, kCurveSize)) {
        error = "QS300 H8 effect-send lookup table is outside SubCPU ROM";
        return false;
    }

    std::array<std::uint8_t, kCurveSize> dry{};
    std::array<std::uint8_t, kCurveSize> wet{};
    std::array<std::uint8_t, kCurveSize> variation{};
    for (std::size_t i = 0; i < kCurveSize; ++i) {
        dry[i] = rom[kDryCurveAddress + i];
        wet[i] = rom[kWetCurveAddress + i];
        variation[i] = rom[kVariationCorrectionAddress + i];
    }
    if (!monotonic_nonincreasing(dry) || !monotonic_nonincreasing(wet) ||
        dry.front() != 0xFFU || wet.front() != 0xFFU ||
        dry.back() != 0U || wet.back() != 0U) {
        error = "QS300 H8 dry/wet attenuation curves failed ROM validation";
        return false;
    }
    m_dry_curve = dry;
    m_wet_curve = wet;
    m_variation_correction = variation;
    m_ready = true;
    return true;
}

void Swp00H8EffectSendCalculator::clear() noexcept {
    m_ready = false;
    m_dry_curve.fill(0U);
    m_wet_curve.fill(0U);
    m_variation_correction.fill(0U);
}

std::uint8_t Swp00H8EffectSendCalculator::multiply_scale_index(
    std::uint8_t sample_send, std::uint8_t scale) noexcept {
    // H8 0x1290A/0x12918/0x1293E: MULXU.W -> SHLL.W -> MOV.B R0H.
    const auto product = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(sample_send) * static_cast<std::uint16_t>(scale));
    const auto shifted = static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(product) << 1U);
    return static_cast<std::uint8_t>(shifted >> 8U);
}

std::uint8_t Swp00H8EffectSendCalculator::add_saturate(
    std::uint8_t base, std::uint8_t correction) noexcept {
    const auto sum = static_cast<std::uint16_t>(base) + static_cast<std::uint16_t>(correction);
    return static_cast<std::uint8_t>(std::min<std::uint16_t>(sum, 0x00FFU));
}


bool Swp00H8EffectSendCalculator::calculate_from_primary_record(
    const Swp00H8EffectSendInput& context,
    const Swp00H8NoteRecordResult& selected_record,
    Swp00H8EffectSendOutput& output,
    std::string& error) const {
    if (!selected_record.primary_record_found) {
        output = {};
        error = "H8 note lookup did not select a primary 30-byte sample record";
        return false;
    }
    if (!selected_record.effect_send_source_is_primary_record) {
        output = {};
        error = "H8 selects the secondary 0x6115B6 object for effect sends; "
                "resolve that object before using primary-record send bytes";
        return false;
    }

    auto input = context;
    input.note_reverb_send = selected_record.record_reverb_send;
    input.note_chorus_send = selected_record.record_chorus_send;
    input.note_variation_send = selected_record.record_variation_send;
    return calculate(input, output, error);
}

bool Swp00H8EffectSendCalculator::calculate(
    const Swp00H8EffectSendInput& input, Swp00H8EffectSendOutput& output,
    std::string& error) const {
    output = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 effect-send tables are not loaded";
        return false;
    }
    if (input.dry_attenuation_index >= kCurveSize ||
        input.variation_correction_index >= kCurveSize) {
        error = "QS300 H8 effect-send table index exceeds 127";
        return false;
    }

    output.dry_attenuation = input.force_dry_mute ? 0xFFU :
        m_dry_curve[input.dry_attenuation_index];
    output.reverb_curve_index = multiply_scale_index(input.note_reverb_send, input.reverb_scale);
    output.chorus_curve_index = multiply_scale_index(input.note_chorus_send, input.chorus_scale);

    // H8 0x12920..0x12946 scales record+7 only in ordinary send mode
    // when the expanded object mode does not match global 0x611C43.
    const bool scale_variation_from_record = input.global_send_mode == 0U &&
        input.object_mode != input.global_mode_selector;
    output.variation_curve_index = scale_variation_from_record
        ? multiply_scale_index(input.note_variation_send, input.variation_scale)
        : input.variation_scale;

    output.reverb_attenuation = m_wet_curve[output.reverb_curve_index];
    output.chorus_attenuation = m_wet_curve[output.chorus_curve_index];
    output.variation_attenuation = m_wet_curve[output.variation_curve_index];
    output.variation_correction = m_variation_correction[input.variation_correction_index];

    // H8 0x12988..0x12996: add correction to Chorus only when 0x600373 == 0.
    if (input.state_600373_is_zero)
        output.chorus_attenuation = add_saturate(output.chorus_attenuation,
                                                  output.variation_correction);

    // H8 0x1299C..0x129BC: Variation correction requires 0x611C42 != 0,
    // ER6+0xE3 != 1 and 0x600372 == 0.
    if (input.global_send_mode != 0U && input.object_mode != 1U &&
        input.state_600372_is_zero)
        output.variation_attenuation = add_saturate(output.variation_attenuation,
                                                     output.variation_correction);
    return true;
}

} // namespace qs300
