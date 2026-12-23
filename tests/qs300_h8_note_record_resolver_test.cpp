#include "qs300/swp00_h8_note_record_resolver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require(bool condition) { if (!condition) std::exit(EXIT_FAILURE); }

void put_be16(std::vector<std::uint8_t>& bytes, std::size_t address,
              std::uint16_t value) {
    bytes[address] = static_cast<std::uint8_t>(value >> 8U);
    bytes[address + 1U] = static_cast<std::uint8_t>(value & 0xFFU);
}

std::vector<std::uint8_t> make_test_rom() {
    std::vector<std::uint8_t> rom(0x80000U, 0U);
    for (std::size_t page = 0; page < qs300::Swp00NoteRecordMap::kPageCount; ++page) {
        for (std::size_t key = 0; key < qs300::Swp00NoteRecordMap::kEntriesPerPage; ++key) {
            const auto record = (page * qs300::Swp00NoteRecordMap::kEntriesPerPage + key) %
                qs300::Swp00NoteRecordMap::kRecordCount;
            const auto offset = static_cast<std::uint16_t>(
                record * qs300::Swp00NoteRecordMap::kRecordSize);
            put_be16(rom, qs300::Swp00NoteRecordMap::kMapBase +
                page * qs300::Swp00NoteRecordMap::kPageBytes + key * 2U, offset);
        }
    }
    // Give page 10 / key 60 a distinct record index and visible send bytes.
    constexpr std::size_t test_record_index = 123U;
    constexpr std::uint16_t test_offset = static_cast<std::uint16_t>(
        test_record_index * qs300::Swp00NoteRecordMap::kRecordSize);
    put_be16(rom, qs300::Swp00NoteRecordMap::kMapBase +
        10U * qs300::Swp00NoteRecordMap::kPageBytes + 60U * 2U, test_offset);
    const auto record = qs300::Swp00NoteRecordMap::kRecordBase + test_offset;
    rom[record + 5U] = 17U;
    rom[record + 6U] = 29U;
    rom[record + 7U] = 41U;
    rom[record + 0x10U] = 0U;
    rom[record + 0x11U] = 7U;
    return rom;
}
}

int main() {
    auto rom = make_test_rom();
    qs300::Swp00NoteRecordMap map;
    std::string error;
    require(map.load_normalized_subcpu(rom, error));

    qs300::Swp00H8NoteRecordResolver resolver;
    qs300::Swp00H8NoteRecordInput input{};
    input.map_page_selector_code = 21U; // H8 selector byte >> 1 => page 10.
    input.normalized_midi_key = 60U;
    input.velocity = 100U;
    input.velocity_sensitivity_depth = 127U;
    input.velocity_sensitivity_offset = 64U;
    input.alternate_key = 60U;
    input.global_mode = 0U;
    input.part_flag_7 = 0U;
    input.per_key_record_table = 0x123400U;

    qs300::Swp00H8NoteRecordResult result;
    require(resolver.resolve(map, input, result));
    require(result.primary_record_found && result.map_page == 10U);
    require(result.record_index == 123U);
    require(result.relative_offset ==
        123U * qs300::Swp00NoteRecordMap::kRecordSize);
    require(result.primary_record_address ==
        qs300::Swp00NoteRecordMap::kRecordBase + result.relative_offset);
    require(result.adjusted_velocity ==
        qs300::Swp00H8NoteRecordResolver::adjust_velocity(100U,127U,64U));
    require(result.secondary_pointer_kind ==
        qs300::Swp00H8RecordPointerKind::PerKeyRecordTable);
    require(result.secondary_record_address == 0x123400U + (60U - 13U) * 16U);
    require(result.selected_record_has_extended_metadata);
    require(result.selected_record_metadata_index == 7U);

    // Exact H8 velocity boundaries: offset below/above center and clamps.
    require(qs300::Swp00H8NoteRecordResolver::adjust_velocity(100U,127U,0U) == 70U);
    require(qs300::Swp00H8NoteRecordResolver::adjust_velocity(100U,127U,127U) == 127U);
    require(qs300::Swp00H8NoteRecordResolver::adjust_velocity(100U,0U,64U) == 1U);

    // Mode 1 + PartState+7 == 1 selects fixed RAM 0x2198 for 6115B6,
    // but the effect-send routine still reads the primary 6115CA record.
    input.global_mode = 1U;
    input.part_flag_7 = 1U;
    require(resolver.resolve(map, input, result));
    require(result.secondary_pointer_kind ==
        qs300::Swp00H8RecordPointerKind::FixedRecordAt2198);
    require(result.secondary_record_address == 0x2198U);
    require(result.effect_send_uses_primary_record);

    // Mode 0 + PartState+7 == 1 aliases 6115B6 to the primary record.
    input.global_mode = 0U;
    input.part_flag_7 = 1U;
    require(resolver.resolve(map, input, result));
    require(result.secondary_pointer_kind ==
        qs300::Swp00H8RecordPointerKind::PrimaryNoteMapRecord);
    require(result.secondary_record_address == result.primary_record_address);

    // Mode 1, flag != 1, out-of-range key uses the fixed RAM fallback.
    input.global_mode = 1U;
    input.part_flag_7 = 0U;
    input.alternate_key = 12U;
    require(resolver.resolve(map, input, result));
    require(result.secondary_record_address == 0x2198U);

    // A 0xFFFF page/key entry is a no-record event, not a fabricated address.
    put_be16(rom, qs300::Swp00NoteRecordMap::kMapBase +
        10U * qs300::Swp00NoteRecordMap::kPageBytes + 60U * 2U, 0xFFFFU);
    qs300::Swp00NoteRecordMap no_record_map;
    require(no_record_map.load_normalized_subcpu(rom, error));
    require(resolver.resolve(no_record_map, input, result));
    require(!result.primary_record_found && result.relative_offset == 0xFFFFU);
    require(result.primary_record_address == 0U);
    return EXIT_SUCCESS;
}
