#pragma once

#include "qs300/swp00_meg_firmware_loader.hpp"
#include "qs300/swp00_h8_meg_register_writer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace qs300 {

struct Swp00H8FamilyBSelector1ApplyResult {
    bool handled{};
    bool complete{};
    std::size_t constant_words_written{};
    std::size_t offset_words_written{};
    std::uint8_t phase_lut_index{};
    std::uint16_t phase_increment{};
};

// H8 handler 0x1A11E: power-on Family-B mode-1 path (RAM 0x60004E=1),
// sub-IDs 0, 1, 2 and 0x0E. The ROM-selected Family-B profile selector
// is independent; the factory power-on descriptor resolves to selector 12.
class Swp00H8MegFamilyBSelector1Applier final {
public:
    static constexpr std::size_t kRomBytes = 0x80000U;
    static constexpr std::uint8_t kPowerOnFamilyBMode = 1U; // H8 0x15A8A -> RAM 0x60004E
    static constexpr std::uint16_t kPowerOnState600054 = 0x6A34U; // H8 0x159B6
    static constexpr std::uint16_t kPowerOnState600056 = 0x83F2U; // H8 0x159C0
    static constexpr std::size_t kCurveAAddress = 0x6E9FCU;
    static constexpr std::size_t kCurveBAddress = 0x6EA2AU;
    static constexpr std::size_t kCurveEntryCount = 256U;
    static constexpr std::size_t kSubId5DestinationAddress = 0x72F31U;
    static constexpr std::size_t kSubId7DestinationAddress = 0x72F2EU;

    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_subcpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    // Returns success/no-op when the independent H8 Family-B mode is not 1.
    // The ROM-selected Family-B profile selector may be any valid table entry
    // (12 for the verified factory power-on descriptor). Sub-ID 5 supports
    // the R1H>=0x40 curve route; sub-ID 7 supports both high and low routes.
    bool apply(const Swp00MegFirmwareImage& image,
               Swp00MegRegisterFile& registers,
               Swp00H8FamilyBSelector1ApplyResult& result,
               std::string& error) const noexcept;

private:
    bool m_ready{};
    std::array<std::uint16_t,128U> m_scalar_lut{};
    std::array<std::uint16_t,128U> m_phase_lut{};
    std::array<std::uint8_t,15U> m_family_b_scale{};
    std::uint8_t m_scalar_destination{};
    std::array<std::uint8_t,3U> m_parameter1_destinations{};
    std::array<std::uint8_t,2U> m_parameter2_destinations{};
    std::array<std::uint8_t,4U> m_default_constant_destinations{};
    std::uint8_t m_phase_base1_index{};
    std::array<std::uint8_t,4U> m_phase_first_destinations{};
    std::uint8_t m_phase_base2_index{};
    std::array<std::uint8_t,4U> m_phase_second_destinations{};
    std::uint8_t m_phase_aux_constant_destination{};
    std::array<float,kCurveEntryCount> m_curve_a{};
    std::array<float,kCurveEntryCount> m_curve_b{};
    std::array<std::uint8_t,3U> m_subid5_destinations{};
    std::array<std::uint8_t,3U> m_subid7_destinations{};
    Swp00H8MegRegisterWriter m_writer;

    static std::uint16_t read_be16(const std::vector<std::uint8_t>& rom,
                                   std::size_t address) noexcept;
    static std::uint32_t read_be32(const std::vector<std::uint8_t>& rom,
                                   std::size_t address) noexcept;
};

} // namespace qs300
