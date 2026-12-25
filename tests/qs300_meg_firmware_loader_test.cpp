#include "qs300/swp00_meg_firmware_loader.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
void write_be16(std::vector<std::uint8_t>& rom, std::size_t address,
                std::uint16_t value) {
    rom[address] = static_cast<std::uint8_t>(value >> 8U);
    rom[address + 1U] = static_cast<std::uint8_t>(value & 0xFFU);
}

void fill_indices(std::vector<std::uint8_t>& rom, std::size_t address,
                  std::size_t count, std::uint8_t first) {
    for (std::size_t i = 0; i < count; ++i)
        rom[address + i] = static_cast<std::uint8_t>(first + i);
}
}

[[noreturn]] void fail_test(int line) {
    std::cerr << "MEG loader test failed at line " << line << '\n';
    std::exit(EXIT_FAILURE);
}
#define FAIL_TEST() fail_test(__LINE__)

int main() {
    std::vector<std::uint8_t> rom(0x80000U, 0U);
    rom[0x6FFA0 + 3U * 10U] = 12U;
    rom[0x38BD2 + 12U] = 3U;
    rom[0x38BDF + 1U] = 1U;
    rom[0x38BDF + 12U] = 1U;
    rom[0x38BEE + 1U] = 1U;

    // Keep the three post-pass output-ramp indexes (0x0B, 0x57, 0xBC)
    // out of all normal coefficient maps so the H8 0x27B18 transform can
    // prove that untouched zero words are initialized to 0x0200.
    std::array<std::uint8_t, 45> a_constants{};
    std::array<std::uint8_t, 28> b_constants{};
    std::array<std::uint8_t, 79> c_constants{};
    std::array<std::uint8_t, 23> default_constants{};
    std::size_t out = 0U;
    for (std::uint8_t i = 0U; i < 46U; ++i)
        if (i != 11U) a_constants[out++] = i;
    out = 0U;
    for (std::uint8_t i = 46U; i < 74U; ++i)
        b_constants[out++] = i;
    out = 0U;
    for (std::uint8_t i = 74U; i < 154U; ++i)
        if (i != 87U) c_constants[out++] = i;
    out = 0U;
    for (std::uint8_t i = 154U; i < 177U; ++i)
        default_constants[out++] = i;
    for (std::size_t i = 0; i < a_constants.size(); ++i)
        rom[0x72E0CU + i] = a_constants[i];
    for (std::size_t i = 0; i < b_constants.size(); ++i)
        rom[0x72E54U + i] = b_constants[i];
    for (std::size_t i = 0; i < c_constants.size(); ++i)
        rom[0x72E7AU + i] = c_constants[i];
    for (std::size_t i = 0; i < default_constants.size(); ++i)
        rom[0x72EE4U + i] = default_constants[i];

    fill_indices(rom, 0x72E39, 27U, 0U);
    fill_indices(rom, 0x72E70, 10U, 27U);
    fill_indices(rom, 0x72EC9, 27U, 37U);

    rom[0x38C48 + 1U] = 1U;
    rom[0x38C48 + 28U] = 2U;

    for (std::size_t i = 0; i < 16U; ++i) {
        write_be16(rom, 0x72322U + 12U * 0x20U + i * 2U,
                   static_cast<std::uint16_t>(0xA000U + i));
        write_be16(rom, 0x724C2U + 12U * 0x20U + i * 2U,
                   static_cast<std::uint16_t>(0xB000U + i));
        write_be16(rom, 0x726A2U + 1U * 0x20U + i * 2U,
                   static_cast<std::uint16_t>(0xC000U + i));
    }
    rom[0x72DB2U + 4U] = 5U;
    rom[0x72DB7U + 4U] = 6U;

    // H8 power-on initializer blocks: A/B/C descriptor pairs.
    rom[0x7028EU] = 1U; rom[0x7028FU] = 0U;
    rom[0x702E0U] = 0x41U; rom[0x702E1U] = 8U; // factory B -> selector 12.
    rom[0x702A2U] = 0x41U; rom[0x702A3U] = 0U; // alternate B -> selector 1.
    rom[0x702B8U] = 5U; rom[0x702B9U] = 0U;
    rom[0x702B8U + 0x1AU] = 0U; // bit 0 of 6002D6 clear -> C selector 1.
    rom[0x6FFD2U] = 1U;
    rom[0x6FFD2U + 8U] = 12U;

    constexpr std::size_t a = 0x70B94U + 3U * 0x90U;
    constexpr std::size_t b = 0x70DD4U + 1U * 0x4CU;
    constexpr std::size_t c = 0x70FE8U + 1U * 0xD4U;
    for (std::size_t i = 0; i < 45U; ++i)
        write_be16(rom, a + i * 2U, static_cast<std::uint16_t>(0x100U + i));
    for (std::size_t i = 0; i < 27U; ++i)
        write_be16(rom, a + 90U + i * 2U, static_cast<std::uint16_t>(0x200U + i));
    for (std::size_t i = 0; i < 28U; ++i)
        write_be16(rom, b + i * 2U, static_cast<std::uint16_t>(0x300U + i));
    for (std::size_t i = 0; i < 10U; ++i)
        write_be16(rom, b + 56U + i * 2U, static_cast<std::uint16_t>(0x400U + i));
    for (std::size_t i = 0; i < 79U; ++i)
        write_be16(rom, c + i * 2U, static_cast<std::uint16_t>(0x500U + i));
    for (std::size_t i = 0; i < 27U; ++i)
        write_be16(rom, c + 158U + i * 2U, static_cast<std::uint16_t>(0x600U + i));

    for (std::size_t i = 0; i < 128U; ++i)
        rom[0x2E602U + i] = static_cast<std::uint8_t>(
            255U - (i * 255U) / 127U);

    // The post-pass table supplies the three output-ramp indexes.
    rom[0x730CC] = 11U;
    rom[0x730CD] = 87U;
    rom[0x730CE] = 188U;

    qs300::Swp00MegFirmwareLoader loader;
    qs300::Swp00MegFirmwareImage image;
    std::string error;
    if (!loader.load_normalized_subcpu(rom, 0x13U, 0U, image, error) ||
        !image.ready || image.family_a_selector != 12U ||
        image.family_a_record != 3U || image.family_b_selector != 12U ||
        image.family_b_record != 1U || image.family_c_record != 1U ||
        image.family_b_mode != 1U ||
        image.registers.meg_control() != 0U)
        FAIL_TEST();

    std::uint16_t word = 0U;
    if (!image.registers.read_constant_word(0U, word) || word != 0x0100U ||
        !image.registers.read_constant_word(46U, word) || word != 0x0300U ||
        !image.registers.read_constant_word(74U, word) || word != 0x0500U)
        FAIL_TEST();

    if (!image.registers.read_constant_word(11U, word) || word != 0x0200U ||
        !image.registers.read_constant_word(87U, word) || word != 0x0200U ||
        !image.registers.read_constant_word(188U, word) || word != 0x0200U)
        FAIL_TEST();

    if (!image.registers.read_offset_word(0U, word) || word != 0x0200U ||
        !image.registers.read_offset_word(1U, word) || word != 0x6C35U ||
        !image.registers.read_offset_word(28U, word) || word != 0x87F3U ||
        image.offset_shadow[0U] != 0x0200U ||
        image.offset_shadow[1U] != 0x0201U ||
        image.offset_shadow[28U] != 0x0401U)
        FAIL_TEST();

    if (image.send_attenuation[0] != 0xFFU ||
        image.send_attenuation[64] != 127U ||
        image.send_attenuation[127] != 0U)
        FAIL_TEST();

    if (image.auxiliary.family_a[0] != 0xA000U ||
        image.auxiliary.family_a[15] != 0xA00FU ||
        image.auxiliary.family_b[0] != 0xB000U ||
        image.auxiliary.family_b[15] != 0xB00FU ||
        image.auxiliary.family_c[0] != 0xC000U ||
        image.auxiliary.family_c[15] != 0xC00FU ||
        image.auxiliary.family_a_effect_selector_0 != 5U ||
        image.auxiliary.family_a_effect_selector_1 != 6U)
        FAIL_TEST();

    auto malformed = rom;
    malformed[0x38C48 + 1U] = 3U;
    if (loader.load_normalized_subcpu(malformed, 0x13U, 0U, image, error) ||
        image.ready || error.empty())
        FAIL_TEST();


    // Explicit selector snapshot: Family-C mode 1 uses its own map, record
    // bank, auxiliary words and MEG control bits.
    qs300::Swp00MegRuntimeSelectors runtime{};
    runtime.family_a = 12U;
    runtime.family_b = 1U;
    runtime.family_c = 2U;
    runtime.family_c_mode = 1U;
    runtime.meg_control_600042 = 0U;
    rom[0x38C05U + 2U] = 1U;
    constexpr std::size_t c1Record = 0x71904U + 1U * 0xD4U;
    for (std::size_t i = 0; i < 79U; ++i)
        write_be16(rom, c1Record + i * 2U, static_cast<std::uint16_t>(0x700U + i));
    for (std::size_t i = 0; i < 27U; ++i)
        write_be16(rom, c1Record + 158U + i * 2U, static_cast<std::uint16_t>(0x800U + i));
    for (std::size_t i = 0; i < 16U; ++i)
        write_be16(rom, 0x72982U + 2U * 0x20U + i * 2U,
                   static_cast<std::uint16_t>(0xD000U + i));

    if (!loader.load_normalized_subcpu(rom, runtime, image, error) ||
        !image.ready || image.family_c_mode != 1U ||
        image.family_c_selector != 2U || image.family_c_record != 1U ||
        image.registers.meg_control() != 0x40U)
        FAIL_TEST();
    if (image.auxiliary.family_c[0] != 0xD000U ||
        image.auxiliary.family_c[15] != 0xD00FU)
        FAIL_TEST();

    return EXIT_SUCCESS;
}
