#pragma once

#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_meg_register_file.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

struct Swp00MegFirmwareImage {
    Swp00MegRegisterFile registers{};
    std::array<std::uint8_t, 128> send_attenuation{};
    std::uint8_t variation_type_msb{};
    std::uint8_t variation_type_lsb{};
    std::uint8_t family_a_selector{};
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
};

} // namespace qs300
