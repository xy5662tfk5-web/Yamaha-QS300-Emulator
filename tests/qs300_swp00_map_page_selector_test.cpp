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
    const std::uint8_t page_base_code[] = {
        0x79,0x0B,0x00,0x80,0x52,0xB3,0x17,0xF3,
        0x10,0x33,0x7A,0x13,0x00,0x03,0xE0,0x48
    };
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
    if (!tables.load_normalized_subcpu(rom, error) || !tables.ready())
        return EXIT_FAILURE;

    if (tables.class_table().size() != 128U ||
        tables.selector_table_a().size() != 128U ||
        tables.selector_table_b().size() != 128U)
        return EXIT_FAILURE;
    if (tables.class_value(8U) != 1U ||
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
