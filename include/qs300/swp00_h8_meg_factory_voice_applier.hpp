#pragma once

#include "qs300/factory_voice_bank.hpp"
#include "qs300/swp00_h8_meg_parameter_transforms.hpp"
#include "qs300/swp00_h8_meg_register_writer.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

struct Swp00H8MegFactoryVoiceRuntimeState {
    std::uint16_t input_e0{};
    std::uint16_t state_6002d6{};
    std::uint8_t update_guard_600043{};
    std::uint8_t update_state_600349{};
};

struct Swp00H8MegFactoryVoiceApplyResult {
    bool handled{};
    bool skipped_by_guard{};
    std::uint8_t normalized_parameter9{};
    std::size_t constant_words_written{};
};

// Applies the verified Family-C mode-0 Voice Common parameter-9 path
// (H8 0x22DFE -> 0x2569A -> 0x277A6) to an already-loaded factory MEG
// profile. Unsupported effect selectors are deliberately left unchanged.
class Swp00H8MegFactoryVoiceApplier final {
public:
    static constexpr std::size_t kPowerOnFamilyCDefaultsAddress = 0x702B8U;
    static constexpr std::size_t kPowerOnInputE0Offset = 0x25U;
    static constexpr std::size_t kPowerOnState6002d6Offset = 0x1AU;

    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_subcpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }
    const Swp00H8MegFactoryVoiceRuntimeState& power_on_runtime_state() const noexcept {
        return m_power_on_runtime_state;
    }

    // Family-C group-2 selector 1 enters H8 0x254E0. Its power-on
    // preamble 0x255D8 calls 0x1BE2A with 0x0200 and writes the result
    // to ROM-mapped destinations 0x730A7 and 0x730A4.
    bool apply_family_c_selector1_default_pair(
        std::uint8_t family_c_mode, std::uint8_t family_c_selector,
        Swp00MegRegisterFile& registers,
        Swp00H8MegFactoryVoiceApplyResult& result,
        std::string& error) const noexcept;

    bool apply_parameter9(
        const FactoryNormalVoice& voice,
        std::uint8_t family_c_mode, std::uint8_t family_c_selector,
        const Swp00H8MegFactoryVoiceRuntimeState& runtime,
        Swp00MegRegisterFile& registers,
        Swp00H8MegFactoryVoiceApplyResult& result,
        std::string& error) const noexcept;

private:
    bool m_ready{};
    Swp00H8MegFactoryVoiceRuntimeState m_power_on_runtime_state{};
    Swp00H8MegParameterTransforms m_transforms;
    Swp00H8MegRegisterWriter m_writer;
};

} // namespace qs300
