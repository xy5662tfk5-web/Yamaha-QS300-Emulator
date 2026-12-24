#include "qs300/swp00_h8_part_note_page_resolver.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void copy(std::vector<std::uint8_t>& rom, std::size_t offset,
          const std::uint8_t* source, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i)
        rom[offset + i] = source[i];
}
}

int main() {
    std::vector<std::uint8_t> rom(0x80000U, 0U);

    const std::uint8_t forward_code[] = {
        0x6A,0x2C,0x00,0x61,0x11,0x32,0x6A,0xAC,0x00,0x61,0x1F,0x03,
        0x0C,0x86,0xE6,0x0F,0xAC,0x02,0x46,0x06,0x86,0x10,0x58,0x00,
        0x00,0x10,0xAC,0x04,0x46,0x06,0x86,0x10,0x58,0x00,0x00,0x06,
        0xAC,0x03,0x46,0x02,0xF6,0x1F,0x0C,0x6C,0x17,0x54,0x17,0x74,
        0x78,0x40,0x6A,0x2C,0x00,0x03,0x8C,0x88,0x6A,0xAC,0x00,0x61,
        0x15,0x61,0x17,0x54,0x79,0x0C,0x01,0x20,0x52,0xC4,0x7A,0x14,
        0x00,0x60,0xC5,0xAE,0x01,0x00,0x6B,0xA4,0x00,0x61,0x15,0x58,
        0x6E,0xC6,0x01,0x0D
    };
    const std::uint8_t reverse_code[] = {
        0x5E,0x02,0xA3,0xEC,0x7A,0x06,0x00,0x60,0xC5,0xAE,0x19,0xDD,
        0x0D,0xD4,0x17,0xF4,0x78,0x40,0x6A,0x2C,0x00,0x03,0x8C,0xA8,
        0x6E,0xEC,0x01,0x0D,0x18,0xCC
    };
    const std::uint8_t queue_status[] = {0x17,0x74,0x78,0x40,0x6A,0x28,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_data1[] = {0x78,0x40,0x6A,0x20,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_data2[] = {0x78,0x40,0x6A,0x29,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_tag[] = {0x78,0x40,0x6A,0x2C,0x00,0x61,0x11,0x32};
    const std::uint8_t extract[] = {0x0C,0x86,0xE6,0x0F};
    copy(rom,0x24A0,forward_code,sizeof(forward_code));
    copy(rom,0x10260,reverse_code,sizeof(reverse_code));
    copy(rom,0x241A,queue_status,sizeof(queue_status));
    copy(rom,0x2448,queue_data1,sizeof(queue_data1));
    copy(rom,0x2482,queue_data2,sizeof(queue_data2));
    copy(rom,0x249E,queue_tag,sizeof(queue_tag));
    copy(rom,0x24AC,extract,sizeof(extract));
    for (std::size_t i = 0; i < 32U; ++i) {
        rom[0x38C88U + i] = static_cast<std::uint8_t>(i);
        rom[0x38CA8U + i] = static_cast<std::uint8_t>(i);
    }

    const std::uint8_t entry_code[] = {0x5E,0x02,0xA3,0xEC,0x0D,0x05,0x0C,0x5B};
    const std::uint8_t input_structure_code[] = {
        0x0C,0x8A,0x01,0x00,0x6B,0x26,0x00,0x61,0x15,0x58
    };
    const std::uint8_t caller_input_code[] = {
        0x0C,0xA0,0x6E,0x68,0x00,0x03,0x5C,0x00,0xF9,0x84
    };
    const std::uint8_t mode_dispatch_code[] = {
        0xAB,0x00,0x47,0x8E,0xAB,0x01,0x47,0x9A,
        0xAB,0x02,0x47,0x86,0x40,0xE2
    };
    const std::uint8_t mode_one_flag1_code[] = {
        0x6E,0x6B,0x00,0x01,0xAB,0x7F,0x46,0x18
    };
    const std::uint8_t mode_one_flag2_code[] = {0x6E,0x6B,0x00,0x02,0x46,0x18};
    const std::uint8_t page_base_store_code[] = {
        0x01,0x00,0x6B,0xA3,0x00,0x61,0x16,0x5C
    };
    const std::uint8_t page_base_code[] = {
        0x79,0x0B,0x00,0x80,0x52,0xB3,0x17,0xF3,
        0x10,0x33,0x7A,0x13,0x00,0x03,0xE0,0x48
    };
    const std::uint8_t class_code[] = {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9A,0x02};
    const std::uint8_t selector_a_code[] = {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9A,0x82};
    const std::uint8_t selector_b_code[] = {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9B,0x02};
    const std::uint8_t selector_b_default[] = {0x6A,0x2B,0x00,0x03,0x9B,0x81};
    copy(rom,0x6916,entry_code,sizeof(entry_code));
    copy(rom,0x6E2A,input_structure_code,sizeof(input_structure_code));
    copy(rom,0x6F88,caller_input_code,sizeof(caller_input_code));
    copy(rom,0x69A4,mode_dispatch_code,sizeof(mode_dispatch_code));
    copy(rom,0x6946,mode_one_flag1_code,sizeof(mode_one_flag1_code));
    copy(rom,0x6966,mode_one_flag2_code,sizeof(mode_one_flag2_code));
    copy(rom,0x69C8,page_base_store_code,sizeof(page_base_store_code));
    copy(rom,0x69B8,page_base_code,sizeof(page_base_code));
    copy(rom,0x693C,class_code,sizeof(class_code));
    copy(rom,0x6954,selector_a_code,sizeof(selector_a_code));
    copy(rom,0x6972,selector_b_code,sizeof(selector_b_code));
    copy(rom,0x6984,selector_b_default,sizeof(selector_b_default));

    for (std::size_t i = 0; i < 128U; ++i) {
        rom[0x39A02U + i] = 0U;
        rom[0x39A82U + i] = 10U;
        rom[0x39B02U + i] = 20U;
    }
    rom[0x39A02U + 1U] = 4U;
    rom[0x39A82U + 1U] = 21U;
    rom[0x39B02U + 1U] = 19U;

    qs300::Swp00PartStateSlotMap slot_map;
    qs300::Swp00MapPageSelectorTables page_tables;
    qs300::Swp00H8PartStateSnapshot state;
    std::string error;
    if (!slot_map.load_normalized_subcpu(rom,error) ||
        !page_tables.load_normalized_subcpu(rom,error))
        return EXIT_FAILURE;

    state.ready = true;
    auto& slot24 = state.records[24U];
    slot24[1U] = 0U;
    slot24[2U] = 1U;
    slot24[3U] = 1U;
    slot24[0x07U] = 1U;
    slot24[0x0CU] = 91U;
    slot24[0x0DU] = 63U;
    slot24[0x11U] = 21U;
    slot24[0x12U] = 62U;
    slot24[0x13U] = 71U;
    slot24[0x14U] = 89U;
    slot24[0xC2U] = 0x12U;
    slot24[0xC3U] = 0x34U;
    slot24[0xC4U] = 0x56U;
    slot24[0xC5U] = 0x78U;
    slot24[0xE3U] = 1U;
    slot24[0x10DU] = 3U;

    qs300::Swp00H8PartNotePageResolver resolver;
    qs300::Swp00H8PartNotePageResult result;
    if (!resolver.resolve(slot_map,page_tables,0xB8U,0x02U,0U,state,result,error) ||
        result.part_state.normalized_index != 24U ||
        result.part_state.slot_index != 24U ||
        result.part_state.state_address != 0x60E0AEU ||
        result.selector_context.lookup_index != 1U ||
        result.page.selector != 4U || result.page.page_base != 0x3E448U ||
        result.page.source != qs300::Swp00MapPageSelectorSource::PrimaryTable)
        return EXIT_FAILURE;

    if (result.part_flag_7 != 1U ||
        result.velocity_sensitivity_depth != 91U ||
        result.velocity_sensitivity_offset != 63U ||
        result.effect_scales.dry_scale != 21U ||
        result.effect_scales.chorus_scale != 62U ||
        result.effect_scales.reverb_scale != 71U ||
        result.effect_scales.variation_scale != 89U ||
        result.effect_scales.object_mode != 1U ||
        result.effect_scales.mode_tag != 3U ||
        result.per_key_record_table != 0x12345678U)
        return EXIT_FAILURE;

    qs300::Swp00H8NoteRecordInput note_input{};
    result.populate_note_record_input(60U, 100U, 60U, 1U, note_input);
    if (note_input.map_page_selector_code != 4U ||
        note_input.normalized_midi_key != 60U || note_input.velocity != 100U ||
        note_input.velocity_sensitivity_depth != 91U ||
        note_input.velocity_sensitivity_offset != 63U ||
        note_input.alternate_key != 60U || note_input.global_mode != 1U ||
        note_input.part_flag_7 != 1U ||
        note_input.per_key_record_table != 0x12345678U)
        return EXIT_FAILURE;

    slot24[1U] = 0x7FU;
    if (!resolver.resolve(slot_map,page_tables,0xC8U,0x02U,1U,state,result,error) ||
        result.part_state.slot_index != 24U || result.page.selector != 21U ||
        result.page.source != qs300::Swp00MapPageSelectorSource::SelectorTableA)
        return EXIT_FAILURE;

    slot24[1U] = 0U;
    slot24[2U] = 0U;
    if (!resolver.resolve(slot_map,page_tables,0xB8U,0x02U,1U,state,result,error) ||
        result.page.selector != 19U ||
        result.page.source != qs300::Swp00MapPageSelectorSource::SelectorTableB)
        return EXIT_FAILURE;
    slot24[2U] = 1U;
    if (!resolver.resolve(slot_map,page_tables,0xB8U,0x02U,1U,state,result,error) ||
        result.page.selector != 20U ||
        result.page.source != qs300::Swp00MapPageSelectorSource::SelectorTableBDefault)
        return EXIT_FAILURE;

    state.records[31U][1U] = 0U;
    state.records[31U][2U] = 0U;
    state.records[31U][3U] = 1U;
    if (!resolver.resolve(slot_map,page_tables,0xB8U,0x03U,0U,state,result,error) ||
        result.part_state.normalized_index != 31U ||
        result.part_state.slot_index != 31U ||
        result.page.selector != 4U)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
