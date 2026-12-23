#include "qs300/swp00_h8_note_record_resolver.hpp"

#include <cstddef>
#include <cstdint>

namespace qs300 {

std::uint8_t Swp00H8NoteRecordResolver::adjust_velocity(
    std::uint8_t velocity, std::uint8_t sensitivity_depth,
    std::uint8_t sensitivity_offset) noexcept {
    // H8 0x0647C..0x064B2:
    // (velocity * depth) as an unsigned byte multiply, shifted left twice
    // in 16 bits, then the upper byte is taken. Add (offset - 0x40) * 2,
    // then clamp to 1..127.
    const auto product = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(velocity) *
        static_cast<std::uint16_t>(sensitivity_depth));
    const auto shifted = static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(product) << 2U);
    const auto scaled = static_cast<std::uint8_t>(shifted >> 8U);

    const auto offset = (static_cast<std::int32_t>(sensitivity_offset) - 0x40) * 2;
    const auto adjusted = static_cast<std::int32_t>(scaled) + offset;
    if (adjusted <= 0)
        return 1U;
    if (adjusted > 127)
        return 127U;
    return static_cast<std::uint8_t>(adjusted);
}

bool Swp00H8NoteRecordResolver::resolve(
    const Swp00NoteRecordMap& map, const Swp00H8NoteRecordInput& input,
    Swp00H8NoteRecordResult& result) const {
    result = {};
    if (!map.ready()) {
        result.error = "QS300 note-record map is not loaded";
        return false;
    }
    if (input.normalized_midi_key > 127U || input.alternate_key > 127U) {
        result.error = "QS300 H8 note index must be 0..127";
        return false;
    }

    result.adjusted_velocity = adjust_velocity(
        input.velocity, input.velocity_sensitivity_depth,
        input.velocity_sensitivity_offset);

    // H8 zeroes ER5, loads PartState+0xC6 into R5H, shifts the 16-bit R5
    // pair right, adds the key, then shifts the 32-bit ER5 left. The shifts
    // combine to selector*0x100 + key*2; the selector is not halved.
    result.map_page = input.map_page_selector_code;
    if (static_cast<std::size_t>(result.map_page) >=
        Swp00NoteRecordMap::kPageCount) {
        result.error = "QS300 H8 note-record page selector resolves outside 23 ROM pages";
        return false;
    }

    if (!map.lookup(result.map_page, input.normalized_midi_key,
                    result.record_index)) {
        // H8 0x064D4..0x064E0 turns 0xFFFF into zero and returns through
        // the no-record branch; it does not fabricate an address.
        result.primary_record_found = false;
        result.relative_offset = 0xFFFFU;
        result.secondary_pointer_kind =
            Swp00H8RecordPointerKind::PrimaryNoteMapRecord;
        // The no-record branch exits before 0x6115B6 selection and before
        // the note effect-send routine runs.
        result.effect_send_uses_primary_record = false;
        result.effect_send_source_is_primary_record = false;
        result.effect_send_record_address = 0U;
        return true;
    }

    result.primary_record_found = true;
    const auto* record = map.select(result.map_page, input.normalized_midi_key);
    if (record == nullptr) {
        result.error = "QS300 H8 note-record map entry resolved without a record";
        return false;
    }
    result.relative_offset = static_cast<std::uint16_t>(
        static_cast<std::size_t>(result.record_index) *
        Swp00NoteRecordMap::kRecordSize);
    result.primary_record_address = static_cast<std::uint32_t>(
        Swp00NoteRecordMap::kRecordBase + result.relative_offset);

    // H8 0x064F2..0x06588 chooses the secondary pointer 0x6115B6:
    // mode 1 + PartState+7 == 1 uses fixed RAM 0x2198;
    // mode 0 + PartState+7 == 1 aliases the primary sample record;
    // otherwise MIDI keys 13..91 address a 16-byte per-key record at
    // PartState+0xC2 + (key-13)*16; outside that range mode 1 uses 0x2198,
    // and other modes alias the primary sample record.
    result.effect_send_uses_primary_record =
        input.global_mode == 1U && input.part_flag_7 == 1U;

    if (input.global_mode == 1U && input.part_flag_7 == 1U) {
        result.secondary_pointer_kind =
            Swp00H8RecordPointerKind::FixedRecordAt2198;
        result.secondary_record_address = 0x2198U;
    } else if (input.global_mode == 0U && input.part_flag_7 == 1U) {
        result.secondary_pointer_kind =
            Swp00H8RecordPointerKind::PrimaryNoteMapRecord;
        result.secondary_record_address = result.primary_record_address;
    } else if (input.alternate_key >= 13U && input.alternate_key <= 91U) {
        result.secondary_pointer_kind =
            Swp00H8RecordPointerKind::PerKeyRecordTable;
        result.alternate_key_in_fixed_range = true;
        // 0x611562 gates this branch, but H8 reloads 0x611564 to calculate
        // the pointer offset. These are separate note-related bytes.
        const auto key_delta = static_cast<std::uint16_t>(
            static_cast<std::uint16_t>(input.normalized_midi_key) - 13U);
        const auto byte_offset = static_cast<std::uint32_t>(key_delta) * 16U;
        result.secondary_record_address = input.per_key_record_table + byte_offset;
    } else if (input.global_mode == 1U) {
        result.secondary_pointer_kind =
            Swp00H8RecordPointerKind::FixedRecordAt2198;
        result.secondary_record_address = 0x2198U;
    } else {
        result.secondary_pointer_kind =
            Swp00H8RecordPointerKind::PrimaryNoteMapRecord;
        result.secondary_record_address = result.primary_record_address;
    }

    result.selected_record_has_extended_metadata = record->raw[0x10U] != 0xFFU;
    result.selected_record_metadata_index = record->raw[0x11U];
    result.record_reverb_send = record->raw[0x05U];
    result.record_chorus_send = record->raw[0x06U];
    result.record_variation_send = record->raw[0x07U];
    result.effect_send_record_address = result.effect_send_uses_primary_record
        ? result.primary_record_address : result.secondary_record_address;
    result.effect_send_source_is_primary_record =
        result.effect_send_record_address == result.primary_record_address;
    return true;
}

} // namespace qs300
