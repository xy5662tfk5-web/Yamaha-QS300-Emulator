#include "qs300/swp00_map_page_selector.hpp"

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void copy(std::vector<std::uint8_t>& rom, std::size_t offset,
          const std::uint8_t* source, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) rom[offset + i] = source[i];
}
}

int main() {
    std::vector<std::uint8_t> rom(qs300::Swp00MapPageSelectorTables::kRomBytes, 0U);

    const std::uint8_t class_code[] = {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9A,0x02};
    const std::uint8_t selector_a_code[] = {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9A,0x82};
    const std::uint8_t selector_b_code[] = {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9B,0x02};
    const std::uint8_t selector_b_default[] = {0x6A,0x2B,0x00,0x03,0x9B,0x81};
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
    copy(rom, 0x6916, entry_code, sizeof(entry_code));
    copy(rom, 0x6E2A, input_structure_code, sizeof(input_structure_code));
    copy(rom, 0x6F88, caller_input_code, sizeof(caller_input_code));
    copy(rom, 0x69A4, mode_dispatch_code, sizeof(mode_dispatch_code));
    copy(rom, 0x6946, mode_one_flag1_code, sizeof(mode_one_flag1_code));
    copy(rom, 0x6966, mode_one_flag2_code, sizeof(mode_one_flag2_code));
    copy(rom, 0x69C8, page_base_store_code, sizeof(page_base_store_code));
    copy(rom, 0x693C, class_code, sizeof(class_code));
    copy(rom, 0x6954, selector_a_code, sizeof(selector_a_code));
    copy(rom, 0x6972, selector_b_code, sizeof(selector_b_code));
    copy(rom, 0x6984, selector_b_default, sizeof(selector_b_default));
    copy(rom, 0x69B8, page_base_code, sizeof(page_base_code));

    // Three raw 128-entry tables, retaining the exact values and sparse exceptions.
    for (std::size_t i = 0; i < 128U; ++i) {
        rom[0x39A02 + i] = 0U;
        rom[0x39A82 + i] = 10U;
        rom[0x39B02 + i] = 20U;
    }
    rom[0x39A02 + 8] = 1U;
    rom[0x39A02 + 16] = 2U;
    rom[0x39A02 + 127] = 8U;
    rom[0x39A82 + 1] = 21U;
    rom[0x39A82 + 8] = 11U;
    rom[0x39A82 + 48] = 17U;
    rom[0x39B02 + 0] = 18U;
    rom[0x39B02 + 1] = 19U;

    qs300::Swp00MapPageSelectorTables tables;
    std::string error;
    qs300::Swp00MapPageSelection selection;
    qs300::Swp00MapPageSelectorContext context;
    if (tables.resolve(context, selection))
        return EXIT_FAILURE;
    if (!tables.load_normalized_subcpu(rom, error) || !tables.ready())
        return EXIT_FAILURE;

    if (tables.class_table().size() != 128U ||
        tables.selector_table_a().size() != 128U ||
        tables.selector_table_b().size() != 128U)
        return EXIT_FAILURE;
    if (tables.primary_selector(8U) != 1U ||
        tables.class_value(127U) != 8U ||
        tables.selector_a(1U) != 21U ||
        tables.selector_a(8U) != 11U ||
        tables.selector_a(127U) != 10U ||
        tables.selector_b(0U) != 18U ||
        tables.selector_b(1U) != 19U ||
        tables.selector_b(127U) != 20U ||
        tables.class_value(128U) != 0xFFU ||
        tables.selector_a(255U) != 0xFFU ||
        tables.selector_b(128U) != 0xFFU)
        return EXIT_FAILURE;

    // Global modes other than 1 use the primary table (values 0..9 are page IDs).
    context.lookup_index = 8U;
    context.global_mode = 0U;
    context.state_flag_1 = 0U;
    context.state_flag_2 = 1U;
    if (!tables.resolve(context, selection) ||
        selection.selector != 1U ||
        selection.page_base != 0x3E148U ||
        selection.source != qs300::Swp00MapPageSelectorSource::PrimaryTable)
        return EXIT_FAILURE;

    context.lookup_index = 127U;
    context.global_mode = 2U;
    if (!tables.resolve(context, selection) ||
        selection.selector != 8U ||
        selection.page_base != 0x3E848U)
        return EXIT_FAILURE;

    context.lookup_index = 16U;
    context.global_mode = 3U;
    if (!tables.resolve(context, selection) ||
        selection.selector != 2U ||
        selection.page_base != 0x3E248U)
        return EXIT_FAILURE;

    // In mode 1, state byte +1 == 0x7F selects table A.
    context.lookup_index = 1U;
    context.global_mode = 1U;
    context.state_flag_1 = 0x7FU;
    context.state_flag_2 = 9U;
    if (!tables.resolve(context, selection) ||
        selection.selector != 21U ||
        selection.page_base != 0x3F548U ||
        selection.source != qs300::Swp00MapPageSelectorSource::SelectorTableA)
        return EXIT_FAILURE;

    // Otherwise a zero state byte +2 selects table B.
    context.state_flag_1 = 0U;
    context.state_flag_2 = 0U;
    if (!tables.resolve(context, selection) ||
        selection.selector != 19U ||
        selection.page_base != 0x3F348U ||
        selection.source != qs300::Swp00MapPageSelectorSource::SelectorTableB)
        return EXIT_FAILURE;

    // A non-zero state byte +2 selects the fixed default: table B[127] == 20.
    context.state_flag_2 = 1U;
    if (!tables.resolve(context, selection) ||
        selection.selector != 20U ||
        selection.page_base != 0x3F448U ||
        selection.source != qs300::Swp00MapPageSelectorSource::SelectorTableBDefault)
        return EXIT_FAILURE;

    if (qs300::Swp00MapPageSelectorTables::part_state_address(0U) != 0x60C5AEU ||
        qs300::Swp00MapPageSelectorTables::part_state_address(1U) != 0x60C6CEU)
        return EXIT_FAILURE;

    std::uint32_t address = 0;
    if (!qs300::Swp00MapPageSelectorTables::map_page_base(0U, address) ||
        address != 0x3E048U)
        return EXIT_FAILURE;
    if (!qs300::Swp00MapPageSelectorTables::map_page_base(21U, address) ||
        address != 0x3F548U)
        return EXIT_FAILURE;
    if (!qs300::Swp00MapPageSelectorTables::map_page_base(22U, address) ||
        address != 0x3F648U)
        return EXIT_FAILURE;
    if (qs300::Swp00MapPageSelectorTables::map_page_base(23U, address))
        return EXIT_FAILURE;

    // A bad selector table must be rejected rather than accepted as an address.
    auto malformed = rom;
    malformed[0x39A82 + 2U] = 23U;
    qs300::Swp00MapPageSelectorTables rejected;
    if (rejected.load_normalized_subcpu(malformed, error) || rejected.ready())
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
