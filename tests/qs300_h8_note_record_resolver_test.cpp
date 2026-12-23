#include "qs300/swp00_h8_note_record_resolver.hpp"
#include "qs300/swp00_h8_effect_send.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

namespace {
void require_at(bool condition, int line) {
    if (!condition) {
        std::fprintf(stderr, "H8 note-record resolver test failed at line %d\\n", line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(condition) require_at((condition), __LINE__)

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
    REQUIRE(map.load_normalized_subcpu(rom, error));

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
    REQUIRE(resolver.resolve(map, input, result));
    REQUIRE(result.primary_record_found && result.map_page == 10U);
    REQUIRE(result.record_index == 123U);
    REQUIRE(result.relative_offset ==
        123U * qs300::Swp00NoteRecordMap::kRecordSize);
    REQUIRE(result.primary_record_address ==
        qs300::Swp00NoteRecordMap::kRecordBase + result.relative_offset);
    REQUIRE(result.adjusted_velocity ==
        qs300::Swp00H8NoteRecordResolver::adjust_velocity(100U,127U,64U));
    REQUIRE(result.secondary_pointer_kind ==
        qs300::Swp00H8RecordPointerKind::PerKeyRecordTable);
    REQUIRE(result.secondary_record_address == 0x123400U + (60U - 13U) * 16U);
    REQUIRE(result.selected_record_has_extended_metadata);
    REQUIRE(result.selected_record_metadata_index == 7U);
    REQUIRE(result.record_reverb_send == 17U);
    REQUIRE(result.record_chorus_send == 29U);
    REQUIRE(result.record_variation_send == 41U);

    // Exact H8 velocity boundaries: offset below/above center and clamps.
    REQUIRE(qs300::Swp00H8NoteRecordResolver::adjust_velocity(100U,127U,0U) == 70U);
    REQUIRE(qs300::Swp00H8NoteRecordResolver::adjust_velocity(100U,127U,127U) == 127U);
    REQUIRE(qs300::Swp00H8NoteRecordResolver::adjust_velocity(100U,0U,64U) == 1U);

    // Mode 1 + PartState+7 == 1 selects fixed RAM 0x2198 for 6115B6,
    // but the effect-send routine still reads the primary 6115CA record.
    input.global_mode = 1U;
    input.part_flag_7 = 1U;
    REQUIRE(resolver.resolve(map, input, result));
    REQUIRE(result.secondary_pointer_kind ==
        qs300::Swp00H8RecordPointerKind::FixedRecordAt2198);
    REQUIRE(result.secondary_record_address == 0x2198U);
    REQUIRE(!result.effect_send_source_is_primary_record);
    REQUIRE(result.effect_send_uses_primary_record);
    REQUIRE(result.effect_send_source_is_primary_record);

    // Mode 0 + PartState+7 == 1 aliases 6115B6 to the primary record.
    input.global_mode = 0U;
    input.part_flag_7 = 1U;
    REQUIRE(resolver.resolve(map, input, result));
    REQUIRE(result.secondary_pointer_kind ==
        qs300::Swp00H8RecordPointerKind::PrimaryNoteMapRecord);
    REQUIRE(result.secondary_record_address == result.primary_record_address);
    REQUIRE(result.effect_send_source_is_primary_record);

    // Mode 1, flag != 1, out-of-range key uses the fixed RAM fallback.
    input.global_mode = 1U;
    input.part_flag_7 = 0U;
    input.alternate_key = 12U;
    REQUIRE(resolver.resolve(map, input, result));
    REQUIRE(result.secondary_record_address == 0x2198U);


    // Compose the H8 map-selected record with the exact H8 wet-send LUT.
    for (std::size_t i = 0; i < 128U; ++i) {
        const auto attenuation = static_cast<std::uint8_t>(
            255U - (i * 255U) / 127U);
        rom[0x2E582U + i] = attenuation;
        rom[0x2E602U + i] = attenuation;
        rom[0x2F1C3U + i] = static_cast<std::uint8_t>((i * 3U) & 0x1FU);
    }
    qs300::Swp00NoteRecordMap send_map;
    REQUIRE(send_map.load_normalized_subcpu(rom, error));
    input.global_mode = 0U;
    input.part_flag_7 = 1U; // 0x6115B6 aliases 0x6115CA.
    input.alternate_key = 60U;
    REQUIRE(resolver.resolve(send_map, input, result));
    REQUIRE(result.effect_send_source_is_primary_record);

    qs300::Swp00H8EffectSendCalculator send_calculator;
    REQUIRE(send_calculator.load_normalized_subcpu(rom, error));
    qs300::Swp00H8EffectSendInput send_context{};
    send_context.dry_attenuation_index = 20U;
    send_context.reverb_scale = 96U;
    send_context.chorus_scale = 88U;
    send_context.variation_scale = 104U;
    send_context.variation_correction_index = 7U;
    send_context.object_mode = 1U;
    send_context.global_mode_selector = 0U;
    send_context.global_send_mode = 0U;
    qs300::Swp00H8EffectSendOutput send_output{};
    REQUIRE(send_calculator.calculate_from_primary_record(
        send_context, result, send_output, error));
    const auto index_for = [](std::uint8_t send, std::uint8_t scale) {
        const auto product = static_cast<std::uint16_t>(
            static_cast<std::uint16_t>(send) * static_cast<std::uint16_t>(scale));
        const auto shifted = static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(product) << 1U);
        return static_cast<std::uint8_t>(shifted >> 8U);
    };
    REQUIRE(send_output.reverb_curve_index == index_for(17U, 96U));
    REQUIRE(send_output.chorus_curve_index == index_for(29U, 88U));
    REQUIRE(send_output.variation_curve_index == index_for(41U, 104U));

    // When H8 chooses a different per-key RAM object, do not replace it
    // with the primary ROM sample record.
    input.global_mode = 0U;
    input.part_flag_7 = 0U;
    REQUIRE(resolver.resolve(send_map, input, result));
    REQUIRE(!result.effect_send_source_is_primary_record);
    REQUIRE(!send_calculator.calculate_from_primary_record(
        send_context, result, send_output, error));
    REQUIRE(!error.empty());

    // A 0xFFFF page/key entry is a no-record event, not a fabricated address.
    put_be16(rom, qs300::Swp00NoteRecordMap::kMapBase +
        10U * qs300::Swp00NoteRecordMap::kPageBytes + 60U * 2U, 0xFFFFU);
    qs300::Swp00NoteRecordMap no_record_map;
    REQUIRE(no_record_map.load_normalized_subcpu(rom, error));
    REQUIRE(resolver.resolve(no_record_map, input, result));
    REQUIRE(!result.primary_record_found && result.relative_offset == 0xFFFFU);
    REQUIRE(result.primary_record_address == 0U);
    return EXIT_SUCCESS;
}
