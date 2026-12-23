#pragma once

#include <cstdint>

namespace qs300 {

// Exact 16-bit cents correction written by the QS300 SubCPU pitch-bend path.
// sensitivity_code is the part-state byte at +0x23 (centered at 0x40);
// pitch_wheel is the MIDI 14-bit value stored at part-state +0x78.
std::int16_t swp00_h8_pitch_bend_cents(std::uint8_t sensitivity_code,
                                       std::uint16_t pitch_wheel) noexcept;

// Converts MIDI RPN 0/0's whole-semitone sensitivity value (0..24) to
// the centered part-state byte consumed by the H8 routine.
std::uint8_t swp00_h8_pitch_bend_sensitivity_code(
    std::uint8_t semitones) noexcept;

} // namespace qs300
