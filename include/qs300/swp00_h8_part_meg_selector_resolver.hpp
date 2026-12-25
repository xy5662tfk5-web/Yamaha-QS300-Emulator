#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "qs300/swp00_h8_part_meg_effect_refresh.hpp"

namespace qs300 {

enum class Swp00H8PartMegSelectorRoute : std::uint8_t {
    None,
    GlobalSpecialCondition, // 0x60FDC4==1 && PartState+0xE3==1 && +0x07==0
    ModeTagMatch            // 0x611C42==0 && PartState+0x10D==0x611C43
};

struct Swp00H8PartMegSelectorInputs {
    static constexpr std::size_t kPartStateBytes = 0x120U;
    static constexpr std::size_t kVoiceDescriptorBytes = 0x20U;
    using PartStateRecord = std::array<std::uint8_t,kPartStateBytes>;
    using VoiceDescriptor = std::array<std::uint8_t,kVoiceDescriptorBytes>;

    PartStateRecord part_state{};
    // Descriptor bytes addressed by the big-endian 32-bit pointer at
    // PartState+0xBE. Required only when PartState+0x07 == 0.
    std::uint32_t voice_descriptor_base{};
    VoiceDescriptor voice_descriptor{};

    std::uint8_t global_selector_60FDBA{};
    std::uint8_t global_gate_60FDC4{};
    std::uint8_t global_send_mode_611C42{};
    std::uint8_t global_mode_selector_611C43{};
    std::uint8_t update_busy_600344{};
    // H8 0x28710 inputs for the derived 0x600373 Chorus mode byte.
    std::uint8_t mode_600352{};
    std::uint8_t source_6002A3{};
};

struct Swp00H8PartMegSelectorResult {
    Swp00H8PartMegSelectorRoute route{Swp00H8PartMegSelectorRoute::None};
    std::uint16_t global_selector_incremented{};
    std::uint8_t chorus_state_600373{};
    std::uint8_t selector_60034B_candidate{}; // R5H used by H8 post-route math
    std::uint8_t selector_60034B{};
    std::uint8_t selector_60034C{};
    bool selector_60034B_written{};
    bool selector_60034C_setter_called{};
    bool selector_60034C_written{};
    bool full_refresh_triggered{};
    bool part_state_offset_102_written{};
    std::uint8_t part_state_offset_102_value{};
    bool part_state_offset_11E_written{};
    std::uint8_t part_state_offset_11E_value{};
};

// Reproduces the two 0x114D8 routing branches that stage 0x60034B and call
// the 0x60034C setter (0x1887E or 0x17C72). Unknown later post-refresh work is
// intentionally not modeled here.
class Swp00H8PartMegSelectorResolver final {
public:
    bool resolve(const Swp00H8PartMegSelectorInputs& input,
                 Swp00H8PartMegSelectorResult& result,
                 std::string& error) const;

    bool make_effect_refresh_inputs(
        const Swp00H8PartMegSelectorInputs& input,
        const Swp00H8PartMegSelectorResult& selector,
        Swp00H8PartMegEffectInputs& effect_inputs,
        bool& refresh_requested,
        std::string& error) const;
};

} // namespace qs300
