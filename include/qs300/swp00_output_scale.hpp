#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace qs300 {

// MAME's SWP00 output stage sends the mixed AWM2/MEG signal through
// put_int_clamp(..., dry >> 6, 0x20000). The per-channel dry bus exposed by
// this project is the pre-shift accumulator, so its full-scale denominator
// is 0x20000 * 64 = 0x800000.
inline constexpr std::int32_t kSwp00OutputPeak = 0x20000;
inline constexpr std::int32_t kSwp00OutputShift = 6;
inline constexpr std::int32_t kSwp00OutputDenominator =
    kSwp00OutputPeak * (1 << kSwp00OutputShift);

inline float swp00_to_float(std::int32_t accumulator) noexcept {
    const auto value = static_cast<double>(accumulator) /
                       static_cast<double>(kSwp00OutputDenominator);
    return static_cast<float>(std::clamp(value, -1.0, 1.0));
}

inline std::int16_t swp00_to_pcm16(std::int32_t accumulator) noexcept {
    const auto scaled = std::llround(
        static_cast<double>(accumulator) * 32768.0 /
        static_cast<double>(kSwp00OutputDenominator));
    const auto bounded = std::clamp<long long>(
        scaled, std::numeric_limits<std::int16_t>::min(),
        std::numeric_limits<std::int16_t>::max());
    return static_cast<std::int16_t>(bounded);
}

} // namespace qs300
