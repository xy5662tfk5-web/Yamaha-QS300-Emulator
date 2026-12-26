#pragma once

#include "qs300/firmware_rom_set.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

using Swp00H8PitchCurve = std::array<std::uint16_t, 1201>;

// Exact 16-bit cents correction written by the QS300 SubCPU pitch-bend path.
// sensitivity_code is the part-state byte at +0x23 (centered at 0x40);
// pitch_wheel is the MIDI 14-bit value stored at part-state +0x78.
std::int16_t swp00_h8_pitch_bend_cents(std::uint8_t sensitivity_code,
                                       std::uint16_t pitch_wheel) noexcept;

// Converts MIDI RPN 0/0's whole-semitone sensitivity value (0..24) to
// the centered part-state byte consumed by the H8 routine.
std::uint8_t swp00_h8_pitch_bend_sensitivity_code(
    std::uint8_t semitones) noexcept;

// Exact signed-cent conversion from QS300 SubCPU routine 0x09B14.
// mode_flags is R1L at routine entry; bits 7..6 select the alternate
// positive-exponent clamp when both are set. The curve is the verified
// 1201-word table at normalized SubCPU ROM 0x2D99A.
std::uint16_t swp00_h8_pitch_word_from_cents(
    std::int16_t cents, std::uint8_t mode_flags,
    const Swp00H8PitchCurve& curve) noexcept;

// Key-dependent pitch correction used by the QS300 SubCPU routine at
// 0x0B3A2. The ROM has separate 128-word coefficients for positive and
// negative inputs. Its callers include the Part Detune path (0x0BA0A) and
// an active voice-state path (0x0B324); neither is the Factory Element PEG
// Pitch Scaling Rate / Center Note parameter.
using Swp00H8PitchKeyScaleTable = std::array<std::uint16_t, 128>;

class Swp00H8PitchKeyScale final {
public:
    static constexpr std::size_t kPositiveTableOffset = 0x2E2FCU;
    static constexpr std::size_t kNegativeTableOffset = 0x2E3FCU;
    static constexpr std::uint8_t kGlobalModeKey = 0x45U;

    // FirmwareRomSet must already have passed the MAME chip/region checks.
    bool load(const FirmwareRomSet& firmware, std::string& error);
    // Test/diagnostic overload: input bytes must be the normalized 512-KiB
    // H8 SubCPU region (MAME ROM_LOAD16_WORD_SWAP already applied).
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_ready; }

    // Reproduces the H8 16x16 unsigned multiply and two's-complement path.
    // global_mode == 1 forces lookup key 0x45; otherwise midi_key is used.
    // Returns false when tables are not loaded or midi_key is outside 0..127.
    bool apply(std::int16_t pitch_input, std::uint8_t midi_key,
               std::uint8_t global_mode, std::int16_t& result) const noexcept;

    // Caller 0x0BA0A reads the current Multipart Part pointer passed via
    // 0x611558. Part offsets +0x09/+0x0A are the two Detune bytes:
    //   (detune_msb << 8) + (sign_extend(detune_lsb) << 4) - 0x0800
    // with 16-bit wraparound. Yamaha documents the default as 08 00.
    static std::int16_t part_detune_input(std::uint8_t detune_msb,
                                          std::uint8_t detune_lsb) noexcept;

    // Separate caller 0x0B324 reads +0x09/+0x0A from the active runtime
    // voice-state record. H8 shifts the low byte four times as an 8-bit
    // value (wraparound; no sign extension), then adds 0xF800.
    // The semantic source of runtime-record byte +0x09 remains unresolved.
    static std::int16_t runtime_voice_pitch_input(std::uint8_t field9,
                                                  std::uint8_t field10) noexcept;

    // Pure form used by deterministic tests and offline trace comparison.
    // lookup_key must be a normalized 7-bit MIDI key (0..127).
    static std::int16_t apply_with_tables(
        std::int16_t pitch_input, std::uint8_t lookup_key,
        const Swp00H8PitchKeyScaleTable& positive,
        const Swp00H8PitchKeyScaleTable& negative) noexcept;

    const Swp00H8PitchKeyScaleTable& positive_table() const noexcept {
        return m_positive;
    }
    const Swp00H8PitchKeyScaleTable& negative_table() const noexcept {
        return m_negative;
    }

private:
    bool m_ready{};
    Swp00H8PitchKeyScaleTable m_positive{};
    Swp00H8PitchKeyScaleTable m_negative{};
};

} // namespace qs300
