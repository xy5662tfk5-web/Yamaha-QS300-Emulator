#pragma once

#include "qs300/swp00_h8_note_record_resolver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {

// Captured H8 memory referenced by the 32-bit pointer at PartState +0xC2.
// H8 0x06536..0x06560 selects one 16-byte entry for alternate keys 13..91
// using normalized_key (0x611564), not alternate_key (0x611562).
struct Swp00H8PerKeyEffectRecordMemorySnapshot {
    static constexpr std::uint8_t kFirstAlternateKey = 13U;
    static constexpr std::uint8_t kLastAlternateKey = 91U;
    static constexpr std::uint32_t kPoolBaseAddress = 0x60E9BEU;
    static constexpr std::size_t kObjectStride = 0x500U;
    static constexpr std::size_t kObjectCount = 4U;
    static constexpr std::size_t kRecordStride = 0x10U;
    // H8 0x10810..0x10834 assigns one 0x500-byte region per object index.
    // Keys 13..91 use the first 79 records; retain the full 80-record block.
    static constexpr std::size_t kStorageRecordCount = kObjectStride/kRecordStride;
    static constexpr std::size_t kSelectableRecordCount =
        static_cast<std::size_t>(kLastAlternateKey-kFirstAlternateKey)+1U;
    using Record = std::array<std::uint8_t,kRecordStride>;

    std::uint32_t base_address{};
    std::array<Record,kStorageRecordCount> records{};
    bool ready{};
};

struct Swp00H8PerKeyEffectRecordSelection {
    std::uint32_t address{};
    std::uint8_t record_index{};
    std::array<std::uint8_t,8U> prefix{};
    bool resolved{};
};

// Resolves the actual secondary 0x6115B6 object address from PartState+0xC2.
// This does not synthesize or default RAM contents: the caller must supply
// the captured 79x16-byte block whose base matches the H8 pointer.
class Swp00H8PerKeyEffectRecordResolver final {
public:
    // Copy one verified 0x500-byte object block from a caller-owned H8 RAM
    // address-space image. The RAM image's base address is explicit; no file
    // offset or fallback object address is inferred here.
    bool capture(const std::uint8_t* ram_bytes,
                 std::size_t ram_size,
                 std::uint32_t ram_base_address,
                 std::uint32_t object_base_address,
                 Swp00H8PerKeyEffectRecordMemorySnapshot& result,
                 std::string& error) const noexcept;

    bool resolve(const Swp00H8NoteRecordInput& input,
                 const Swp00H8NoteRecordResult& note_record,
                 const Swp00H8PerKeyEffectRecordMemorySnapshot& memory,
                 Swp00H8PerKeyEffectRecordSelection& result,
                 std::string& error) const noexcept;
};

} // namespace qs300
