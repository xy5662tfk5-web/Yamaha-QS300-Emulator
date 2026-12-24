#pragma once

#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_h8_note_record_resolver.hpp"
#include "qs300/swp00_h8_part_effect_state.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// H8 object/sample-record inputs captured at routine 0x1270A. The scale
// bytes are the effective R5/R4/E5 values after the routine's earlier
// branch logic; no Program/Element interpretation is assumed here.
struct Swp00H8EffectSendInput {
    std::uint8_t dry_attenuation_index{};       // ER6 + 0x11
    std::uint8_t reverb_scale{};                // effective R5, normally ER6 + 0x13
    std::uint8_t chorus_scale{};                // effective R4, normally ER6 + 0x12
    std::uint8_t variation_scale{};             // E5, normally ER6 + 0x14
    std::uint8_t note_reverb_send{};             // selected sample record + 0x05
    std::uint8_t note_chorus_send{};             // selected sample record + 0x06
    std::uint8_t note_variation_send{};          // selected sample record + 0x07
    std::uint8_t variation_correction_index{};   // ER3 + 0x41
    std::uint8_t object_mode{};                  // ER6 + 0xE3
    std::uint8_t global_mode_selector{};         // RAM 0x611C43
    std::uint8_t part_state_mode_tag{};           // PartState +0x10D
    std::uint8_t global_send_mode{};              // RAM 0x611C42
    bool state_600372_is_zero{};
    bool state_600373_is_zero{};
    bool force_dry_mute{};                       // H8 branch writes 0xFF to 0x611FB6
    bool force_dry_open{};                       // H8 branch writes 0x00 to 0x611FB6
};

struct Swp00H8EffectSendOutput {
    std::uint8_t dry_attenuation{};               // RAM 0x611FB6
    std::uint8_t reverb_attenuation{};            // RAM 0x611FB5
    std::uint8_t chorus_attenuation{};            // RAM 0x611FB7
    std::uint8_t variation_attenuation{};         // RAM 0x611FB8
    std::uint8_t reverb_curve_index{};
    std::uint8_t chorus_curve_index{};
    std::uint8_t variation_curve_index{};
    std::uint8_t variation_correction{};
};


enum class Swp00H8DryAttenuationPath : std::uint8_t {
    RomCurve,
    ForceOpen,
    ForceMute
};

struct Swp00H8EffectSendBranchContext {
    Swp00H8PartEffectScales part_state{};
    std::uint8_t global_send_mode{};            // RAM 0x611C42
    std::uint8_t global_mode_selector{};        // RAM 0x611C43
    std::uint8_t global_mode{};                 // RAM 0x60FDC0
    std::uint8_t part_flag_7{};                 // PartState +0x07
    std::uint8_t variation_correction_index{};  // ER3 +0x41
    bool expanded_object_active{};              // ER3 +0x4A != 0
    bool state_600372_is_zero{};
    bool state_600373_is_zero{};
    // H8-selected secondary 0x6115B6 RAM object; only offsets +5/+6/+7
    // are read by the effect-send routine, the rest remains uninterpreted.
    bool secondary_effect_record_available{};
    std::array<std::uint8_t,8> secondary_effect_record_prefix{};
};

struct Swp00H8EffectSendBranchResult {
    bool should_calculate_effect_sends{};
    bool requires_effect_record{};
    Swp00H8DryAttenuationPath dry_path{Swp00H8DryAttenuationPath::RomCurve};
    Swp00H8EffectSendInput calculator_input{};
    std::uint8_t selected_record_variation_send{};
};

class Swp00H8EffectSendBranchResolver final {
public:
    // Mirrors H8 0x12728..0x12904 before the fixed-point lookups.
    // Secondary 0x6115B6 RAM/per-key payloads are rejected until decoded.
    bool resolve(const Swp00H8EffectSendBranchContext& context,
                 const Swp00H8NoteRecordResult* selected_record,
                 Swp00H8EffectSendBranchResult& result,
                 std::string& error) const;
};

class Swp00H8EffectSendCalculator final {
public:
    static constexpr std::size_t kRomBytes = 0x80000U;
    static constexpr std::size_t kDryCurveAddress = 0x2E582U;
    static constexpr std::size_t kWetCurveAddress = 0x2E602U;
    static constexpr std::size_t kVariationCorrectionAddress = 0x2F1C3U;
    static constexpr std::size_t kCurveSize = 128U;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    // Mirrors H8 0x1270A..0x129BC: MULXU.W, SHLL.W, MOV.B R0H,
    // ROM lookup, byte addition and carry saturation. No float math.
    bool calculate(const Swp00H8EffectSendInput& input,
                   Swp00H8EffectSendOutput& output,
                   std::string& error) const;

    // Uses the primary ROM record only when H8 selected that record (or the
    // 0x6115B6 pointer aliases it) for the effect-send routine.
    bool calculate_from_primary_record(
        const Swp00H8EffectSendInput& context,
        const Swp00H8NoteRecordResult& selected_record,
        Swp00H8EffectSendOutput& output,
        std::string& error) const;

    const std::array<std::uint8_t, kCurveSize>& dry_curve() const noexcept { return m_dry_curve; }
    const std::array<std::uint8_t, kCurveSize>& wet_curve() const noexcept { return m_wet_curve; }
    const std::array<std::uint8_t, kCurveSize>& variation_correction_curve() const noexcept { return m_variation_correction; }

private:
    bool m_ready{};
    std::array<std::uint8_t, kCurveSize> m_dry_curve{};
    std::array<std::uint8_t, kCurveSize> m_wet_curve{};
    std::array<std::uint8_t, kCurveSize> m_variation_correction{};

    static std::uint8_t multiply_scale_index(std::uint8_t sample_send,
                                              std::uint8_t scale) noexcept;
    static std::uint8_t add_saturate(std::uint8_t base,
                                     std::uint8_t correction) noexcept;
};

} // namespace qs300
