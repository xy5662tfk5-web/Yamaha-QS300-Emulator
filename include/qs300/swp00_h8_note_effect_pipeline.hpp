#pragma once

#include "qs300/swp00_h8_effect_send.hpp"
#include "qs300/swp00_h8_note_record_resolver.hpp"
#include "qs300/swp00_h8_part_note_page_resolver.hpp"
#include "qs300/swp00_h8_per_key_effect_record_resolver.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace qs300 {

// Runtime values not stored in the 0x120-byte PartState record. They are
// passed by the active H8 event/object context and remain explicit inputs.
struct Swp00H8NoteEffectPipelineInput {
    std::uint8_t midi_status{};
    std::uint8_t routing_tag{};
    std::uint8_t global_mode{};              // RAM 0x60FDC0
    std::uint8_t normalized_midi_key{};      // RAM 0x611564
    std::uint8_t velocity{};                 // RAM 0x611565 before PartState adjustment
    std::uint8_t alternate_key{};             // RAM 0x611562
    std::uint8_t global_send_mode{};          // RAM 0x611C42
    std::uint8_t global_mode_selector{};      // RAM 0x611C43
    std::uint8_t variation_correction_index{};// ER3+0x41
    bool expanded_object_active{};            // ER3+0x4A != 0
    // Enable only when the active H8 object is materialized from the
    // selected record extension: byte +0x10 marks extension presence and
    // byte +0x11 carries its correction index. Otherwise supply the exact
    // live ER3 values above.
    bool derive_effect_object_state_from_note_record{};
    bool state_600372_is_zero{};
    bool state_600373_is_zero{};
    // First eight bytes at H8's secondary 0x6115B6 address.
    bool secondary_effect_record_available{};
    std::array<std::uint8_t,8> secondary_effect_record_prefix{};
    // Optional capture of the H8 object memory addressed by PartState+0xC2.
    // If the active 0x6115B6 route selects a per-key entry, the pipeline
    // resolves its address and reads the first eight bytes automatically.
    const Swp00H8PerKeyEffectRecordMemorySnapshot* per_key_effect_record_memory{};
};

struct Swp00H8NoteEffectPipelineResult {
    Swp00H8PartNotePageResult part{};
    Swp00H8NoteRecordResult note_record{};
    Swp00H8EffectSendBranchResult branches{};
    Swp00H8EffectSendOutput attenuation{};
    bool note_record_found{};
    bool attenuation_values_valid{};
};

// Joins the independently audited H8 MIDI/PartState/page/record/effect stages.
// The pipeline consumes a runtime PartState snapshot; it never fabricates one
// from a factory Voice. Per-key secondary 0x6115B6 records are selected
// through the PartState+0xC2 pointer when a caller supplies a matching
// captured 79x16-byte H8 memory snapshot. Legacy explicit prefixes remain
// accepted for callers that already decoded the active RAM object.
class Swp00H8NoteEffectPipeline final {
public:
    bool resolve(const Swp00PartStateSlotMap& slot_map,
                 const Swp00MapPageSelectorTables& page_tables,
                 const Swp00H8PartStateSnapshot& part_state_snapshot,
                 const Swp00NoteRecordMap& note_map,
                 const Swp00H8EffectSendCalculator& send_calculator,
                 const Swp00H8NoteEffectPipelineInput& input,
                 Swp00H8NoteEffectPipelineResult& result,
                 std::string& error) const;
};

} // namespace qs300
