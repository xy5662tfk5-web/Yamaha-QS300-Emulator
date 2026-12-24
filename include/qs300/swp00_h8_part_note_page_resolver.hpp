#pragma once

#include "qs300/swp00_map_page_selector.hpp"
#include "qs300/swp00_part_state_slot_map.hpp"
#include "qs300/swp00_h8_part_effect_state.hpp"
#include "qs300/swp00_h8_note_record_resolver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {

// Snapshot of the 32 internal state records at 0x60C5AE, each 0x120 bytes.
// The H8 MIDI parser selects one record through the trailer/slot permutation.
struct Swp00H8PartStateSnapshot {
    static constexpr std::size_t kSlotCount = Swp00PartStateSlotMap::kTableEntries;
    static constexpr std::size_t kRecordBytes = Swp00PartStateSlotMap::kStateStride;
    using Record = std::array<std::uint8_t, kRecordBytes>;

    std::array<Record, kSlotCount> records{};
    bool ready{};
};

struct Swp00H8PartNotePageResult {
    Swp00PartStateSlotSelection part_state{};
    Swp00MapPageSelectorContext selector_context{};
    Swp00MapPageSelection page{};

    // Additional fields read from the same selected 0x120-byte PartState.
    Swp00H8PartEffectScales effect_scales{};
    std::uint8_t part_flag_7{};
    std::uint8_t velocity_sensitivity_depth{};
    std::uint8_t velocity_sensitivity_offset{};
    std::uint32_t per_key_record_table{};

    // Populate the H8 note-record lookup input using this slot's literal
    // map-page selector, velocity sensitivity, flag and per-key pointer.
    void populate_note_record_input(std::uint8_t normalized_midi_key,
                                    std::uint8_t velocity,
                                    std::uint8_t alternate_key,
                                    std::uint8_t global_mode,
                                    Swp00H8NoteRecordInput& input) const noexcept;
};

// Joins the verified H8 MIDI trailer-to-slot routing with the 0x06916
// per-part page selector. For the selected slot, +1/+2 are selector flags,
// and +3 is the lookup index read through the active 0x611558 pointer.
class Swp00H8PartNotePageResolver final {
public:
    bool resolve(const Swp00PartStateSlotMap& slot_map,
                 const Swp00MapPageSelectorTables& page_tables,
                 std::uint8_t midi_status,
                 std::uint8_t routing_tag,
                 std::uint8_t global_mode,
                 const Swp00H8PartStateSnapshot& state,
                 Swp00H8PartNotePageResult& result,
                 std::string& error) const noexcept;
};

} // namespace qs300
