#pragma once

#include "qs300/swp00_h8_part_effect_command_dispatcher.hpp"
#include "qs300/swp00_h8_part_note_page_resolver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// Owns the 32 H8 MIDI PartState effect fields used by note-page selection and
// the note-on dry/Reverb/Chorus/Variation attenuation path. The slot is
// supplied by the already-verified MIDI routing layer; 0x611F03 remains a
// separate command-dispatch selector and is not confused with the MIDI tag.
class Swp00H8PartEffectStateBank final {
public:
    static constexpr std::size_t kSlotCount =
        Swp00H8PartStateSnapshot::kSlotCount;
    static constexpr std::size_t kRecordBytes =
        Swp00H8PartStateSnapshot::kRecordBytes;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    // Import an already captured complete 32 x 0x120-byte RAM image. The
    // effect setter model owns the first 0x10E bytes of each record; the
    // remaining 18 bytes are preserved unchanged.
    bool load_snapshot(const Swp00H8PartStateSnapshot& snapshot,
                       std::string& error);

    bool dispatch_for_slot(std::size_t slot,
                           const Swp00H8PartEffectCommand& command,
                           const Swp00H8PartEffectMode& mode,
                           Swp00H8PartEffectCommandResult& result,
                           std::string& error) noexcept;

    // Use this after the existing MIDI channel/routing-tag resolver has
    // selected a PartState slot. This overload checks the slot-map contract
    // and exposes the selected slot to the caller.
    bool dispatch_for_midi_slot(const Swp00PartStateSlotMap& slot_map,
                                std::uint8_t midi_status,
                                std::uint8_t routing_tag,
                                const Swp00H8PartEffectCommand& command,
                                const Swp00H8PartEffectMode& mode,
                                Swp00PartStateSlotSelection& selection,
                                Swp00H8PartEffectCommandResult& result,
                                std::string& error) noexcept;

    bool copy_snapshot(Swp00H8PartStateSnapshot& snapshot,
                       std::string& error) const noexcept;
    bool scales(std::size_t slot, Swp00H8PartEffectScales& scales,
                std::string& error) const noexcept;

private:
    bool m_ready{};
    Swp00H8PartEffectCommandDispatcher m_dispatcher{};
    std::array<Swp00H8PartEffectState, kSlotCount> m_states{};
    Swp00H8PartStateSnapshot m_snapshot{};
};

} // namespace qs300
