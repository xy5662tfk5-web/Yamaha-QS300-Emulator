#pragma once

#include "qs300/swp00_h8_effect_send.hpp"
#include "qs300/swp00_h8_note_effect_pipeline.hpp"
#include "qs300/swp00_h8_part_effect_state_bank.hpp"
#include "qs300/swp00_h8_part_state_power_on_initializer.hpp"
#include "qs300/swp00_map_page_selector.hpp"
#include "qs300/swp00_note_record_map.hpp"
#include "qs300/swp00_part_state_slot_map.hpp"
#include "qs300/swp00_part_state_slot_map.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// One firmware-validated entry point for the H8 PartState -> note-record ->
// dry/Reverb/Chorus/Variation calculation. The caller imports the active
// 32-slot PartState RAM image; this class does not synthesize unknown startup
// defaults from a Factory Voice.
class Swp00H8EffectRuntime final {
public:
    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_ready; }
    bool has_part_state_snapshot() const noexcept { return m_state_bank.ready() && m_snapshot_loaded; }

    // Exposes the firmware-validated MIDI/routing-tag map for renderer-side
    // active-PartState refresh. The returned map is immutable and owned here.
    const Swp00PartStateSlotMap& part_state_slot_map() const noexcept { return m_slot_map; }

    bool load_part_state_snapshot(const Swp00H8PartStateSnapshot& snapshot,
                                  std::string& error);

    // Replays the verified H8 power-on writes over a caller-supplied baseline
    // 32-slot RAM image. Unknown PartState bytes are preserved, not guessed.
    bool initialize_power_on_part_state(
        const Swp00H8PartStateSnapshot& baseline,
        Swp00H8PartStatePowerOnImage& image,
        std::string& error) const noexcept;

    // Accepts an already decoded H8 parameter command and uses the verified
    // MIDI-status + routing-tag tables to choose which of the 32 PartStates
    // receives it. The command's 0x611F03 routing flag remains independent.
    bool dispatch_parameter(std::uint8_t midi_status,
                            std::uint8_t routing_tag,
                            const Swp00H8PartEffectCommand& command,
                            const Swp00H8PartEffectMode& mode,
                            Swp00PartStateSlotSelection& selection,
                            Swp00H8PartEffectCommandResult& result,
                            std::string& error) noexcept;

    // Resolve the active part's map page, sample record, H8 branch conditions
    // and ROM attenuation tables. This is a core runtime call, not yet wired
    // to JUCE's live MIDI/audio callback.
    bool process_note(const Swp00H8NoteEffectPipelineInput& input,
                      Swp00H8NoteEffectPipelineResult& result,
                      std::string& error) const;

    bool copy_part_state_snapshot(Swp00H8PartStateSnapshot& snapshot,
                                  std::string& error) const noexcept;
    bool part_effect_scales(std::size_t slot,
                            Swp00H8PartEffectScales& scales,
                            std::string& error) const noexcept;

private:
    bool m_ready{};
    bool m_snapshot_loaded{};
    Swp00PartStateSlotMap m_slot_map{};
    Swp00MapPageSelectorTables m_page_tables{};
    Swp00NoteRecordMap m_note_map{};
    Swp00H8EffectSendCalculator m_send_calculator{};
    Swp00H8PartEffectStateBank m_state_bank{};
    Swp00H8PartStatePowerOnInitializer m_power_on_initializer{};
    Swp00H8NoteEffectPipeline m_pipeline{};
};

} // namespace qs300
