#pragma once

#include "qs300/firmware_rom_set.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// Runtime selector bytes consumed by H8 0x190F6:
// 60004D (A), 60004E (B), 60004F (C), 60004C (C mode).
struct Swp00MegRuntimeSelectors {
    std::uint8_t family_a{};
    std::uint8_t family_b{};
    std::uint8_t family_c{};
    std::uint8_t family_c_mode{};
    std::uint8_t meg_control_600042{};
};

struct Swp00H8MegSelectorInputs {
    std::uint8_t family_a_type{};   // RAM 0x611BFE
    std::uint8_t family_a_index{};  // RAM 0x611BFF
    std::uint8_t family_b_type{};   // RAM 0x611C12
    std::uint8_t family_b_index{};  // RAM 0x611C13
    std::uint8_t family_c_type{};   // RAM 0x611C28
    std::uint8_t family_c_index{};  // RAM 0x611C29
    std::uint16_t mode_flags_6002d6{};
    std::uint8_t current_family_c_selector{};
    std::uint8_t current_family_c_mode{};
    std::uint8_t meg_control_600042{};
};

class Swp00H8MegSelectorResolver final {
public:
    static constexpr std::size_t kRomBytes = 0x80000U;
    static constexpr std::size_t kFamilyALowMap = 0x6FF6EU;
    static constexpr std::size_t kFamilyAHighMap = 0x6FFA0U;
    static constexpr std::size_t kFamilyBTypeMap = 0x6FFD2U;
    static constexpr std::size_t kFamilyCTypeMap = 0x70090U;
    static constexpr std::size_t kFamilyCModeMap = 0x701D0U;
    static constexpr std::size_t kFamilyCSpecialSelectorMap = 0x70086U;
    static constexpr std::size_t kFamilyCSpecialModeMap = 0x701C6U;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    bool resolve(const Swp00H8MegSelectorInputs& input,
                 Swp00MegRuntimeSelectors& selectors,
                 std::string& error) const noexcept;

    // Reconstruct H8 power-on copies 0x10DC2..0x10E24 from ROM into
    // RAM 0x611BFE/0x611C12/0x611C28, then execute the normal selector logic.
    bool resolve_power_on_defaults(std::uint8_t global_mode,
                                   Swp00MegRuntimeSelectors& selectors,
                                   std::string& error) const noexcept;

private:
    bool m_ready{};
    std::vector<std::uint8_t> m_sub_cpu;
};

} // namespace qs300
