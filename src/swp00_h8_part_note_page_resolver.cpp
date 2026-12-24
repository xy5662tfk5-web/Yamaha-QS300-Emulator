#include "qs300/swp00_h8_part_note_page_resolver.hpp"

namespace qs300 {

bool Swp00H8PartNotePageResolver::resolve(
    const Swp00PartStateSlotMap& slot_map,
    const Swp00MapPageSelectorTables& page_tables,
    std::uint8_t midi_status,
    std::uint8_t routing_tag,
    std::uint8_t global_mode,
    const Swp00H8PartStateSnapshot& state,
    Swp00H8PartNotePageResult& result,
    std::string& error) const noexcept {
    result = {};
    error.clear();

    if (!slot_map.ready()) {
        error = "QS300 H8 part-state slot map is not loaded";
        return false;
    }
    if (!page_tables.ready()) {
        error = "QS300 H8 map-page selector tables are not loaded";
        return false;
    }
    if (!state.ready) {
        error = "QS300 H8 part-state RAM snapshot is not available";
        return false;
    }

    if (!slot_map.resolve(midi_status, routing_tag, result.part_state)) {
        error = "QS300 H8 MIDI status/routing trailer did not resolve a part-state slot";
        return false;
    }

    const auto slot = static_cast<std::size_t>(result.part_state.slot_index);
    if (slot >= state.records.size()) {
        error = "QS300 H8 part-state slot is outside the 32-record RAM image";
        result = {};
        return false;
    }

    const auto& record = state.records[slot];
    result.selector_context.lookup_index = record[3U];
    result.selector_context.global_mode = global_mode;
    result.selector_context.state_flag_1 = record[1U];
    result.selector_context.state_flag_2 = record[2U];

    if (!page_tables.resolve(result.selector_context, result.page)) {
        error = "QS300 H8 page selector rejected the selected part-state context";
        result = {};
        return false;
    }

    result.part_flag_7 = record[0x07U];
    result.velocity_sensitivity_depth = record[0x0CU];
    result.velocity_sensitivity_offset = record[0x0DU];
    result.effect_scales.dry_scale = record[0x11U];
    result.effect_scales.chorus_scale = record[0x12U];
    result.effect_scales.reverb_scale = record[0x13U];
    result.effect_scales.variation_scale = record[0x14U];
    result.effect_scales.object_mode = record[0xE3U];
    result.effect_scales.mode_tag = record[0x10DU];
    result.per_key_record_table =
        (static_cast<std::uint32_t>(record[0xC2U]) << 24U) |
        (static_cast<std::uint32_t>(record[0xC3U]) << 16U) |
        (static_cast<std::uint32_t>(record[0xC4U]) << 8U) |
        static_cast<std::uint32_t>(record[0xC5U]);
    return true;
}

void Swp00H8PartNotePageResult::populate_note_record_input(
    std::uint8_t normalized_midi_key, std::uint8_t velocity,
    std::uint8_t alternate_key, std::uint8_t global_mode,
    Swp00H8NoteRecordInput& input) const noexcept {
    input.map_page_selector_code = page.selector;
    input.normalized_midi_key = normalized_midi_key;
    input.velocity = velocity;
    input.velocity_sensitivity_depth = velocity_sensitivity_depth;
    input.velocity_sensitivity_offset = velocity_sensitivity_offset;
    input.alternate_key = alternate_key;
    input.global_mode = global_mode;
    input.part_flag_7 = part_flag_7;
    input.per_key_record_table = per_key_record_table;
}

} // namespace qs300
