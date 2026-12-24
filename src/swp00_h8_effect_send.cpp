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



bool Swp00H8EffectSendBranchResolver::resolve(
    const Swp00H8EffectSendBranchContext& context,
    const Swp00H8NoteRecordResult* selected_record,
    Swp00H8EffectSendBranchResult& result,
    std::string& error) const {
    result = {};
    error.clear();

    auto& input = result.calculator_input;
    input.dry_attenuation_index = context.part_state.dry_scale;
    input.reverb_scale = context.part_state.reverb_scale;
    input.chorus_scale = context.part_state.chorus_scale;
    input.variation_scale = context.part_state.variation_scale;
    input.object_mode = context.part_state.object_mode;
    input.part_state_mode_tag = context.part_state.mode_tag;
    input.global_mode_selector = context.global_mode_selector;
    input.global_send_mode = context.global_send_mode;
    input.variation_correction_index = context.variation_correction_index;
    input.state_600372_is_zero = context.state_600372_is_zero;
    input.state_600373_is_zero = context.state_600373_is_zero;

    const auto set_dry_path = [&](Swp00H8DryAttenuationPath path) {
        result.dry_path = path;
        input.force_dry_open = path == Swp00H8DryAttenuationPath::ForceOpen;
        input.force_dry_mute = path == Swp00H8DryAttenuationPath::ForceMute;
    };

    // H8 0x12728: object-mode 1 is a dedicated path.
    if (context.part_state.object_mode == 1U) {
        if (!context.expanded_object_active) {
            set_dry_path(Swp00H8DryAttenuationPath::ForceMute);
            input.reverb_scale = 0U;
            input.chorus_scale = 0U;
            input.variation_scale = 0x7FU;
            return true; // 0x128DA skips all wet-send writes.
        }
        set_dry_path(Swp00H8DryAttenuationPath::ForceOpen);
        input.variation_scale = 0U;
    } else if (context.global_send_mode != 0U) {
        // H8 0x12782..0x128B2: dry LUT + raw PartState scales.
        set_dry_path(Swp00H8DryAttenuationPath::RomCurve);
    } else if (context.part_state.mode_tag != context.global_mode_selector) {
        // H8 0x1278C..0x12886: mode-tag mismatch forces dry open and E5=0.
        set_dry_path(Swp00H8DryAttenuationPath::ForceOpen);
        input.variation_scale = 0U;
    } else if (!context.expanded_object_active) {
        // H8 0x1279C..0x127B2: matching tag but inactive object mutes dry;
        // the final 0x128DA guard skips the wet-send block.
        set_dry_path(Swp00H8DryAttenuationPath::ForceMute);
        input.reverb_scale = 0U;
        input.chorus_scale = 0U;
        input.variation_scale = 0x7FU;
        return true;
    } else {
        // H8 0x127B6..0x12814 tests the +7 Variation byte of the selected
        // effect record; it may be the primary ROM record or secondary RAM.
        result.requires_effect_record = true;
        if (selected_record == nullptr || !selected_record->primary_record_found) {
            error = "QS300 matching-mode send branch needs the selected note record";
            return false;
        }
        const bool expected_primary =
            (context.global_mode == 1U && context.part_flag_7 == 1U) ||
            selected_record->secondary_pointer_kind ==
                Swp00H8RecordPointerKind::PrimaryNoteMapRecord;
        if (selected_record->effect_send_source_is_primary_record != expected_primary) {
            error = "H8 selected-record source disagrees with PartState/global-mode routing";
            return false;
        }

        std::uint8_t selected_variation_send = selected_record->record_variation_send;
        if (!selected_record->effect_send_source_is_primary_record) {
            if (!context.secondary_effect_record_available) {
                error = "H8 selected secondary 0x6115B6; its first eight RAM bytes are required";
                return false;
            }
            selected_variation_send = context.secondary_effect_record_prefix[7U];
        }
        result.selected_record_variation_send = selected_variation_send;
        if (selected_variation_send == 0U) {
            set_dry_path(Swp00H8DryAttenuationPath::RomCurve);
            input.variation_scale = 0U;
        } else {
            set_dry_path(Swp00H8DryAttenuationPath::ForceMute);
            input.reverb_scale = 0U;
            input.chorus_scale = 0U;
            input.variation_scale = 0x7FU;
        }
    }

    // H8 0x128DA: no note send calculations when ER3+0x4A is zero.
    if (!context.expanded_object_active)
        return true;

    // H8 0x128F2 selects ER1 from 0x6115CA or 0x6115B6. Send bytes are always
    // read at +5/+6/+7 of the pointer selected by this branch.
    if (selected_record == nullptr || !selected_record->primary_record_found) {
        error = "Active QS300 effect sends need a resolved note-record pointer";
        return false;
    }
    const bool expected_primary =
        (context.global_mode == 1U && context.part_flag_7 == 1U) ||
        selected_record->secondary_pointer_kind ==
            Swp00H8RecordPointerKind::PrimaryNoteMapRecord;
    if (selected_record->effect_send_source_is_primary_record != expected_primary) {
        error = "H8 effect-record pointer does not match the note-record resolver";
        return false;
    }

    if (selected_record->effect_send_source_is_primary_record) {
        input.note_reverb_send = selected_record->record_reverb_send;
        input.note_chorus_send = selected_record->record_chorus_send;
        input.note_variation_send = selected_record->record_variation_send;
    } else {
        if (!context.secondary_effect_record_available) {
            error = "H8 selected secondary 0x6115B6; its first eight RAM bytes are required";
            return false;
        }
        input.note_reverb_send = context.secondary_effect_record_prefix[5U];
        input.note_chorus_send = context.secondary_effect_record_prefix[6U];
        input.note_variation_send = context.secondary_effect_record_prefix[7U];
        result.selected_record_variation_send = input.note_variation_send;
    }

    result.requires_effect_record = true;
    result.should_calculate_effect_sends = true;
    return true;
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
        (input.force_dry_open ? 0U : m_dry_curve[input.dry_attenuation_index]);
    output.reverb_curve_index = multiply_scale_index(input.note_reverb_send, input.reverb_scale);
    output.chorus_curve_index = multiply_scale_index(input.note_chorus_send, input.chorus_scale);

    // H8 0x12928..0x12940 compares PartState+0x10D with RAM 0x611C43.
    // PartState+0xE3 is a separate object-mode field used by correction logic.
    const bool scale_variation_from_record = input.global_send_mode == 0U &&
        input.part_state_mode_tag != input.global_mode_selector;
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
