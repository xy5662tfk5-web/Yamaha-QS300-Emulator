#pragma once

#include "qs300/swp00_h8_part_note_page_resolver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// The secondary H8 per-slot RAM object cleared by 0x9B8A.
// This is separate from the 0x120-byte PartState record at 0x60C5AE.
struct Swp00H8PartStatePowerOnAuxiliarySnapshot {
    static constexpr std::size_t kSlotCount = 32U;
    static constexpr std::size_t kRecordBytes = 0x9AU;
    using Record = std::array<std::uint8_t,kRecordBytes>;

    std::array<Record,kSlotCount> records{};
    // Mirrors written by 0xBFC4: 0x611578 + slot and 0x611F7B + slot.
    std::array<std::uint8_t,kSlotCount> mirror_611578{};
    std::array<std::uint8_t,kSlotCount> mirror_611F7B{};

    // Exact global RAM values assigned by the two startup routines.
    std::uint8_t ram_611598{0xFFU};
    std::uint8_t ram_611599{};
    std::uint8_t ram_61159A{0x20U};
    std::uint8_t ram_6115E3{};
    std::uint8_t ram_6115E5{1U};
    std::uint8_t ram_6115DE{0xFFU};
    std::uint8_t ram_611D7F{};
    std::uint8_t ram_611F9B{};
};

struct Swp00H8PartStatePowerOnImage {
    Swp00H8PartStateSnapshot part_state{};
    Swp00H8PartStatePowerOnAuxiliarySnapshot auxiliary{};
};

// Replays only the explicit PartState/sidecar writes made by the H8 cold-start
// routines at 0x9B8A and 0xBDC4. Unwritten PartState bytes are copied from the
// caller's baseline snapshot: effect sends, object-mode, and routing-tag bytes
// are deliberately not guessed from a Factory Voice.
class Swp00H8PartStatePowerOnInitializer final {
public:
    static constexpr std::size_t kPartStateBaseAddress = 0x60C5AEU;
    static constexpr std::size_t kPartStateStride = 0x120U;
    static constexpr std::size_t kSecondaryStateBaseAddress = 0x60FDCAU;
    static constexpr std::size_t kSecondaryStateStride = 0x9AU;

    bool load(const FirmwareRomSet& firmware,std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_subcpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    bool initialize(const Swp00H8PartStateSnapshot& baseline,
                    Swp00H8PartStatePowerOnImage& image,
                    std::string& error) const noexcept;

private:
    bool m_ready{};
};

} // namespace qs300
