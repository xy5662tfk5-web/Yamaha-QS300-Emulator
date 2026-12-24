#include "qs300/swp00_h8_effect_send.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require(bool condition) { if (!condition) std::exit(EXIT_FAILURE); }

qs300::Swp00H8NoteRecordResult primary_record(std::uint8_t variation) {
    qs300::Swp00H8NoteRecordResult record{};
    record.primary_record_found = true;
    record.effect_send_uses_primary_record = true;
    record.effect_send_source_is_primary_record = true;
    record.secondary_pointer_kind = qs300::Swp00H8RecordPointerKind::PrimaryNoteMapRecord;
    record.record_reverb_send = 40U;
    record.record_chorus_send = 50U;
    record.record_variation_send = variation;
    return record;
}
}

int main() {
    qs300::Swp00H8EffectSendBranchResolver resolver;
    qs300::Swp00H8EffectSendBranchContext context{};
    qs300::Swp00H8EffectSendBranchResult result{};
    auto record = primary_record(0U);
    std::string error;

    context.part_state.dry_scale = 21U;
    context.part_state.reverb_scale = 71U;
    context.part_state.chorus_scale = 62U;
    context.part_state.variation_scale = 89U;
    context.part_state.object_mode = 1U;
    context.part_state.mode_tag = 3U;
    context.global_send_mode = 0U;
    context.global_mode_selector = 3U;
    context.expanded_object_active = true;

    // E3==1: dry is forced open; R5/R4 remain raw and E5 is zero.
    require(resolver.resolve(context, &record, result, error));
    require(result.should_calculate_effect_sends);
    require(result.dry_path == qs300::Swp00H8DryAttenuationPath::ForceOpen);
    require(result.calculator_input.force_dry_open);
    require(result.calculator_input.reverb_scale == 71U);
    require(result.calculator_input.chorus_scale == 62U);
    require(result.calculator_input.variation_scale == 0U);

    // Inactive expanded object skips all wet-send writes.
    context.expanded_object_active = false;
    require(resolver.resolve(context, nullptr, result, error));
    require(!result.should_calculate_effect_sends);
    require(result.dry_path == qs300::Swp00H8DryAttenuationPath::ForceMute);

    // Global send mode != 0: dry LUT and raw R5/R4/E5.
    context.part_state.object_mode = 0U;
    context.expanded_object_active = true;
    context.global_send_mode = 1U;
    context.part_state.variation_scale = 88U;
    require(resolver.resolve(context, &record, result, error));
    require(result.should_calculate_effect_sends);
    require(result.dry_path == qs300::Swp00H8DryAttenuationPath::RomCurve);
    require(result.calculator_input.reverb_scale == 71U);
    require(result.calculator_input.chorus_scale == 62U);
    require(result.calculator_input.variation_scale == 88U);

    // Send mode zero, mode-tag mismatch: dry opens and E5 is zero.
    context.global_send_mode = 0U;
    context.part_state.mode_tag = 2U;
    require(resolver.resolve(context, &record, result, error));
    require(result.dry_path == qs300::Swp00H8DryAttenuationPath::ForceOpen);
    require(result.calculator_input.variation_scale == 0U);

    // Matching mode tag plus record Variation=0: dry LUT, raw R5/R4, E5=0.
    context.part_state.mode_tag = 3U;
    record = primary_record(0U);
    require(resolver.resolve(context, &record, result, error));
    require(result.dry_path == qs300::Swp00H8DryAttenuationPath::RomCurve);
    require(result.calculator_input.reverb_scale == 71U);
    require(result.calculator_input.chorus_scale == 62U);
    require(result.calculator_input.variation_scale == 0U);

    // Matching tag plus nonzero record Variation: mute dry, zero R5/R4, E5=0x7F.
    record = primary_record(23U);
    require(resolver.resolve(context, &record, result, error));
    require(result.dry_path == qs300::Swp00H8DryAttenuationPath::ForceMute);
    require(result.calculator_input.reverb_scale == 0U);
    require(result.calculator_input.chorus_scale == 0U);
    require(result.calculator_input.variation_scale == 0x7FU);

    // The H8 pointer can select a secondary per-key object; never use primary bytes.
    record = primary_record(0U);
    record.secondary_pointer_kind = qs300::Swp00H8RecordPointerKind::PerKeyRecordTable;
    record.effect_send_source_is_primary_record = false;
    context.global_mode = 0U;
    context.part_flag_7 = 0U;
    require(!resolver.resolve(context, &record, result, error));
    require(!error.empty());

    context.secondary_effect_record_available = true;
    context.secondary_effect_record_prefix[5U] = 70U;
    context.secondary_effect_record_prefix[6U] = 80U;
    context.secondary_effect_record_prefix[7U] = 23U;
    require(resolver.resolve(context, &record, result, error));
    require(result.should_calculate_effect_sends);
    require(result.selected_record_variation_send == 23U);
    require(result.calculator_input.note_reverb_send == 70U);
    require(result.calculator_input.note_chorus_send == 80U);
    require(result.calculator_input.note_variation_send == 23U);

    // Fixed address 0x2198 feeds the same +5/+6/+7 offsets when selected.
    record.secondary_pointer_kind = qs300::Swp00H8RecordPointerKind::FixedRecordAt2198;
    context.global_mode = 1U;
    context.part_flag_7 = 0U;
    context.secondary_effect_record_prefix[5U] = 33U;
    context.secondary_effect_record_prefix[6U] = 44U;
    context.secondary_effect_record_prefix[7U] = 0U;
    require(resolver.resolve(context, &record, result, error));
    require(result.calculator_input.note_reverb_send == 33U);
    require(result.calculator_input.note_chorus_send == 44U);

    // Variation multiplier compares PartState+0x10D, not object mode +0xE3.
    std::vector<std::uint8_t> rom(0x80000U, 0U);
    for (std::size_t i = 0; i < 128U; ++i) {
        const auto value = static_cast<std::uint8_t>(255U - (i * 255U) / 127U);
        rom[0x2E582U + i] = value;
        rom[0x2E602U + i] = value;
    }
    qs300::Swp00H8EffectSendCalculator calculator;
    require(calculator.load_normalized_subcpu(rom, error));
    qs300::Swp00H8EffectSendInput input{};
    input.dry_attenuation_index = 10U;
    input.reverb_scale = 32U;
    input.chorus_scale = 32U;
    input.variation_scale = 64U;
    input.note_reverb_send = 32U;
    input.note_chorus_send = 32U;
    input.note_variation_send = 32U;
    input.object_mode = 2U;
    input.global_send_mode = 0U;
    input.global_mode_selector = 3U;
    input.part_state_mode_tag = 3U;
    qs300::Swp00H8EffectSendOutput output{};
    require(calculator.calculate(input, output, error));
    require(output.variation_curve_index == 64U); // mode tag matches: use E5 directly
    input.object_mode = 3U;
    input.part_state_mode_tag = 2U;
    require(calculator.calculate(input, output, error));
    const auto product = static_cast<std::uint16_t>(32U * 64U);
    const auto shifted = static_cast<std::uint16_t>(product << 1U);
    require(output.variation_curve_index == static_cast<std::uint8_t>(shifted >> 8U));
    return EXIT_SUCCESS;
}
