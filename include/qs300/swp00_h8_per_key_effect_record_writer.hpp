#pragma once

#include "qs300/swp00_h8_per_key_effect_record_resolver.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace qs300 {

enum class Swp00H8PerKeyEffectSend : std::uint8_t {
    Reverb = 0x05U,
    Chorus = 0x06U,
    Variation = 0x07U
};

struct Swp00H8PerKeyEffectRecordWriteResult {
    bool written{};
    bool skipped_by_part_flag{};
    bool skipped_by_key_range{};
    bool part_state_reverb_mirror_written{};
    std::uint8_t key{};
    std::uint8_t value{};
    std::uint8_t record_index{};
    std::uint32_t record_address{};
};

// H8 0x3A20/0x3A8C/0x3AEC consume packed R0:
// R0L=key, R0H=send value. PartState+0xC2 points to the active object table.
class Swp00H8PerKeyEffectRecordWriter final {
public:
    using PartStateRecord = std::array<std::uint8_t,0x120U>;

    bool write(PartStateRecord& part_state,
               Swp00H8PerKeyEffectRecordMemorySnapshot& memory,
               Swp00H8PerKeyEffectSend send,
               std::uint16_t packed_h8_r0,
               Swp00H8PerKeyEffectRecordWriteResult& result,
               std::string& error) const noexcept;
};

} // namespace qs300
