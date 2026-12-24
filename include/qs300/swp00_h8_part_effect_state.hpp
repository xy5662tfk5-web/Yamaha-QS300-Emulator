#pragma once

#include "qs300/firmware_rom_set.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// The four values written by the QS300 H8 effect-parameter setters into the
// MIDI PartState object addressed by RAM 0x611558.
enum class Swp00H8PartEffectParameter : std::uint8_t {
    DryScale = 0x11,
    ChorusScale = 0x12,
    ReverbScale = 0x13,
    VariationScale = 0x14
};

// Side effects performed by the Reverb/Chorus setters after the PartState
// byte has been written. These are actions in the firmware, not DSP values.
enum class Swp00H8PartEffectUpdate : std::uint8_t {
    None,
    ReverbImmediate,            // H8 0x02F22 -> 0x188D2
    ReverbMatchingModeRefresh,  // H8 0x02F22 -> 0x17B28 -> 0x02A3CA
    ChorusImmediate,            // H8 0x02F9A -> 0x18942
    ChorusMatchingModeRefresh   // H8 0x02F9A -> 0x17B96 -> 0x02A3CA
};

struct Swp00H8PartEffectMode {
    std::uint8_t global_send_mode{};      // RAM 0x611C42
    std::uint8_t global_mode_selector{};  // RAM 0x611C43
};

struct Swp00H8PartEffectWriteResult {
    std::uint8_t part_state_offset{};
    std::uint8_t value{};
    Swp00H8PartEffectUpdate update{Swp00H8PartEffectUpdate::None};
};

struct Swp00H8PartEffectScales {
    std::uint8_t dry_scale{};       // PartState +0x11
    std::uint8_t chorus_scale{};    // PartState +0x12
    std::uint8_t reverb_scale{};    // PartState +0x13
    std::uint8_t variation_scale{}; // PartState +0x14
    std::uint8_t object_mode{};     // PartState +0xE3
    std::uint8_t mode_tag{};        // PartState +0x10D
};

class Swp00H8PartEffectState final {
public:
    static constexpr std::size_t kRomBytes = 0x80000U;
    static constexpr std::size_t kSnapshotBytes = 0x10EU;
    static constexpr std::size_t kDrySetterAddress = 0x02EF2U;
    static constexpr std::size_t kReverbSetterAddress = 0x02F22U;
    static constexpr std::size_t kVariationSetterAddress = 0x02F8AU;
    static constexpr std::size_t kChorusSetterAddress = 0x02F9AU;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    // A caller may seed the model from a captured PartState image. This copies
    // only the bytes needed by the four effect parameters and their H8 branches.
    bool load_snapshot(const std::vector<std::uint8_t>& part_state,
                       std::string& error);
    bool load_snapshot(const std::array<std::uint8_t, kSnapshotBytes>& part_state,
                       std::string& error);
    bool copy_snapshot(std::array<std::uint8_t, kSnapshotBytes>& part_state,
                       std::string& error) const noexcept;

    // Models the byte write and the exact H8 branch that follows it.
    // Values are intentionally not clamped or re-scaled here.
    bool write(Swp00H8PartEffectParameter parameter, std::uint8_t value,
               const Swp00H8PartEffectMode& mode,
               Swp00H8PartEffectWriteResult& result,
               std::string& error) noexcept;

    bool read(std::size_t part_state_offset, std::uint8_t& value) const noexcept;
    Swp00H8PartEffectScales scales() const noexcept;

private:
    bool m_ready{};
    std::array<std::uint8_t, kSnapshotBytes> m_part_state{};

    static Swp00H8PartEffectUpdate update_for_reverb(
        std::uint8_t object_mode, std::uint8_t mode_tag,
        const Swp00H8PartEffectMode& mode) noexcept;
    static Swp00H8PartEffectUpdate update_for_chorus(
        std::uint8_t object_mode, std::uint8_t mode_tag,
        const Swp00H8PartEffectMode& mode) noexcept;
};

} // namespace qs300
