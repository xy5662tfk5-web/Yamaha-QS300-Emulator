#pragma once

#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_meg_register_file.hpp"
#include "qs300/swp00_h8_meg_selector_resolver.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

struct Swp00MegAuxiliaryParameters {
    // H8 0x203F8 copies these 16-word family records into RAM
    // 0x600264, 0x600284 and 0x6002A4 before effect-specific expansion.
    std::array<std::uint16_t, 16> family_a{};
    std::array<std::uint16_t, 16> family_b{};
    std::array<std::uint16_t, 16> family_c{};
    // Raw selector outputs read from the two H8 effect-dispatch lookup tables.
    std::uint8_t family_a_effect_selector_0{};
    std::uint8_t family_a_effect_selector_1{};
};

struct Swp00MegFirmwareImage {
    Swp00MegRegisterFile registers{};
    // Raw H8 RAM 0x6001E4 shadow words before the per-index bias is applied
    // by writer 0x27908. registers.offsets() holds the final SWP00 values.
    std::array<std::uint16_t,Swp00MegRegisterFile::kOffsetRegisterCount> offset_shadow{};
    Swp00MegAuxiliaryParameters auxiliary{};
    std::array<std::uint8_t, 128> send_attenuation{};
    std::uint8_t variation_type_msb{};
    std::uint8_t variation_type_lsb{};
    std::uint8_t family_a_selector{};
    // Family-B ROM record selector (0..14), not the H8 0x60004E mode byte.
    std::uint8_t family_b_selector{1U};
    // Cold-start H8 state: 0x15A8A sets RAM 0x60004E to mode 1.
    std::uint8_t family_b_mode{1U};
    std::uint8_t family_c_selector{1U};
    std::uint8_t family_c_mode{};
    std::uint8_t family_a_record{};
    std::uint8_t family_b_record{1U};
    std::uint8_t family_c_record{1U};
    bool ready{};
};

class Swp00MegFirmwareLoader final {
public:
    bool load_factory_voice(const FirmwareRomSet& firmware,
                            std::uint8_t variation_type_msb,
                            std::uint8_t variation_type_lsb,
                            Swp00MegFirmwareImage& image,
                            std::string& error) const;

    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::uint8_t variation_type_msb,
                                std::uint8_t variation_type_lsb,
                                Swp00MegFirmwareImage& image,
                                std::string& error) const;

    bool load_factory_voice(const FirmwareRomSet& firmware,
                            const Swp00MegRuntimeSelectors& selectors,
                            Swp00MegFirmwareImage& image,
                            std::string& error) const;

    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                const Swp00MegRuntimeSelectors& selectors,
                                Swp00MegFirmwareImage& image,
                                std::string& error) const;
};

} // namespace qs300
