#include "qs300/swp00_h8_effect_runtime.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace qs300 {

bool Swp00H8EffectRuntime::load(
    const FirmwareRomSet& firmware,std::string& error) {
    if(!firmware.ready()) {
        clear();
        error="QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}

bool Swp00H8EffectRuntime::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,std::string& error) {
    clear();
    error.clear();
    Swp00PartStateSlotMap slot_map;
    Swp00MapPageSelectorTables page_tables;
    Swp00NoteRecordMap note_map;
    Swp00H8EffectSendCalculator send_calculator;
    Swp00H8PartEffectStateBank state_bank;
    Swp00H8PartStatePowerOnInitializer power_on_initializer;

    if(!slot_map.load_normalized_subcpu(rom,error) ||
       !page_tables.load_normalized_subcpu(rom,error) ||
       !note_map.load_normalized_subcpu(rom,error) ||
       !send_calculator.load_normalized_subcpu(rom,error) ||
       !state_bank.load_normalized_subcpu(rom,error) ||
       !power_on_initializer.load_normalized_subcpu(rom,error)) {
        clear();
        return false;
    }

    m_slot_map=std::move(slot_map);
    m_page_tables=std::move(page_tables);
    m_note_map=std::move(note_map);
    m_send_calculator=std::move(send_calculator);
    m_state_bank=std::move(state_bank);
    m_power_on_initializer=std::move(power_on_initializer);
    m_snapshot_loaded=false;
    m_ready=true;
    return true;
}

void Swp00H8EffectRuntime::clear() noexcept {
    m_ready=false;
    m_snapshot_loaded=false;
    m_slot_map.clear();
    m_page_tables.clear();
    m_note_map.clear();
    m_send_calculator.clear();
    m_state_bank.clear();
    m_power_on_initializer.clear();
}

bool Swp00H8EffectRuntime::initialize_power_on_part_state(
    const Swp00H8PartStateSnapshot& baseline,
    Swp00H8PartStatePowerOnImage& image,
    std::string& error) const noexcept {
    image={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 effect runtime is not loaded from firmware";
        return false;
    }
    return m_power_on_initializer.initialize(baseline,image,error);
}

bool Swp00H8EffectRuntime::load_part_state_snapshot(
    const Swp00H8PartStateSnapshot& snapshot,std::string& error) {
    error.clear();
    if(!m_ready) {
        error="QS300 H8 effect runtime is not loaded from firmware";
        return false;
    }
    if(!m_state_bank.load_snapshot(snapshot,error)) {
        m_snapshot_loaded=false;
        return false;
    }
    m_snapshot_loaded=true;
    return true;
}

bool Swp00H8EffectRuntime::dispatch_parameter(
    std::uint8_t midi_status,std::uint8_t routing_tag,
    const Swp00H8PartEffectCommand& command,
    const Swp00H8PartEffectMode& mode,
    Swp00PartStateSlotSelection& selection,
    Swp00H8PartEffectCommandResult& result,
    std::string& error) noexcept {
    selection={};
    result={};
    error.clear();
    if(!m_ready || !m_snapshot_loaded) {
        error="QS300 H8 effect runtime needs firmware and a PartState snapshot";
        return false;
    }
    return m_state_bank.dispatch_for_midi_slot(
        m_slot_map,midi_status,routing_tag,command,mode,
        selection,result,error);
}

bool Swp00H8EffectRuntime::process_note(
    const Swp00H8NoteEffectPipelineInput& input,
    Swp00H8NoteEffectPipelineResult& result,
    std::string& error) const {
    result={};
    error.clear();
    if(!m_ready || !m_snapshot_loaded) {
        error="QS300 H8 effect runtime needs firmware and a PartState snapshot";
        return false;
    }

    Swp00H8PartStateSnapshot snapshot{};
    if(!m_state_bank.copy_snapshot(snapshot,error))
        return false;
    return m_pipeline.resolve(m_slot_map,m_page_tables,snapshot,m_note_map,
                              m_send_calculator,input,result,error);
}

bool Swp00H8EffectRuntime::copy_part_state_snapshot(
    Swp00H8PartStateSnapshot& snapshot,std::string& error) const noexcept {
    snapshot={};
    error.clear();
    if(!m_ready || !m_snapshot_loaded) {
        error="QS300 H8 effect runtime has no imported PartState snapshot";
        return false;
    }
    return m_state_bank.copy_snapshot(snapshot,error);
}

bool Swp00H8EffectRuntime::part_effect_scales(
    std::size_t slot,Swp00H8PartEffectScales& scales,
    std::string& error) const noexcept {
    scales={};
    error.clear();
    if(!m_ready || !m_snapshot_loaded) {
        error="QS300 H8 effect runtime has no imported PartState snapshot";
        return false;
    }
    return m_state_bank.scales(slot,scales,error);
}

} // namespace qs300
