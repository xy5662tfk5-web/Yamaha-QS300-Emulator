#pragma once

#include "qs300/swp00_h8_part_meg_selector_resolver.hpp"
#include "qs300/swp00_h8_part_note_page_resolver.hpp"
#include "qs300/swp00_part_state_slot_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// Flat, byte-for-byte H8 external-RAM capture. The captured window is
// 0x600000..0x611FFF inclusive (0x12000 bytes). It contains the 32 PartState
// records, the packet routing trailer and the global selector/gate bytes.
// No cold-start values are synthesized by this class.
class Swp00H8RuntimeRamSnapshot final {
public:
    static constexpr std::uint32_t kRamBaseAddress=0x600000U;
    static constexpr std::size_t kRamBytes=0x12000U;

    static constexpr std::uint32_t kPartStateBaseAddress=0x60C5AEU;
    static constexpr std::uint32_t kRoutingTagAddress=0x611F03U;
    static constexpr std::uint32_t kGlobalSelectorAddress=0x60FDBAU;
    static constexpr std::uint32_t kGlobalGateAddress=0x60FDC4U;
    static constexpr std::uint32_t kGlobalSendModeAddress=0x611C42U;
    static constexpr std::uint32_t kGlobalModeSelectorAddress=0x611C43U;
    static constexpr std::uint32_t kUpdateBusyAddress=0x600344U;
    static constexpr std::uint32_t kChorusModeAddress=0x600352U;
    static constexpr std::uint32_t kChorusSourceAddress=0x6002A3U;

    bool load(const std::vector<std::uint8_t>& raw_ram,std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    std::uint8_t routing_tag() const noexcept;
    bool copy_part_state_snapshot(Swp00H8PartStateSnapshot& snapshot,
                                  std::string& error) const noexcept;

    // Resolve the H8 MIDI-status + imported routing trailer against the ROM
    // permutation and build selector inputs entirely from captured RAM.
    // If PartState+0x07 is zero, the Voice Descriptor pointer at +0xBE must
    // point to a complete 0x20-byte descriptor inside this captured window.
    bool make_part_meg_selector_inputs(
        const Swp00PartStateSlotMap& slot_map,
        std::uint8_t midi_status,
        Swp00PartStateSlotSelection& selection,
        Swp00H8PartMegSelectorInputs& inputs,
        std::string& error) const noexcept;

private:
    bool m_ready{};
    std::array<std::uint8_t,kRamBytes> m_ram{};

    bool contains(std::uint32_t address,std::size_t length) const noexcept;
    std::uint8_t read8(std::uint32_t address) const noexcept;
    std::uint32_t read_be32(std::uint32_t address) const noexcept;
};

} // namespace qs300
