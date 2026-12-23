#pragma once

#include <array>
#include <cstdint>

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

} // namespace qs300
