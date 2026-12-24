#include "qs300/swp00_h8_part_effect_state_bank.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

bool Swp00H8PartEffectStateBank::load(
    const FirmwareRomSet& firmware,std::string& error) {
    if(!firmware.ready()) {
        clear();
        error="QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}

bool Swp00H8PartEffectStateBank::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,std::string& error) {
    clear();
    error.clear();
    if(rom.size()!=Swp00H8PartEffectState::kRomBytes) {
        error="Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }

    Swp00H8PartEffectCommandDispatcher dispatcher;
    if(!dispatcher.load_normalized_subcpu(rom,error))
        return false;

    Swp00H8PartEffectState validator;
    if(!validator.load_normalized_subcpu(rom,error))
        return false;

    std::array<Swp00H8PartEffectState,kSlotCount> states{};
    states.fill(validator);

    m_dispatcher=dispatcher;
    m_states=states;
    m_snapshot={};
    m_ready=true;
    return true;
}

void Swp00H8PartEffectStateBank::clear() noexcept {
    m_ready=false;
    m_dispatcher.clear();
    for(auto& state:m_states)
        state.clear();
    m_snapshot={};
}

bool Swp00H8PartEffectStateBank::load_snapshot(
    const Swp00H8PartStateSnapshot& snapshot,std::string& error) {
    error.clear();
    if(!m_ready) {
        error="QS300 H8 PartState effect bank is not validated against firmware";
        return false;
    }
    if(!snapshot.ready) {
        error="QS300 H8 PartState snapshot is not marked ready";
        return false;
    }

    auto candidate_states=m_states;
    for(std::size_t slot=0;slot<kSlotCount;++slot) {
        std::array<std::uint8_t,Swp00H8PartEffectState::kSnapshotBytes> bytes{};
        std::copy_n(snapshot.records[slot].begin(),bytes.size(),bytes.begin());
        if(!candidate_states[slot].load_snapshot(bytes,error))
            return false;
    }
    m_states=candidate_states;
    m_snapshot=snapshot;
    return true;
}

bool Swp00H8PartEffectStateBank::dispatch_for_slot(
    std::size_t slot,const Swp00H8PartEffectCommand& command,
    const Swp00H8PartEffectMode& mode,
    Swp00H8PartEffectCommandResult& result,std::string& error) noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 PartState effect bank is not loaded";
        return false;
    }
    if(!m_snapshot.ready) {
        error="QS300 H8 PartState RAM snapshot must be loaded before dispatch";
        return false;
    }
    if(slot>=kSlotCount) {
        error="QS300 H8 PartState slot index must be 0..31";
        return false;
    }
    if(!m_dispatcher.dispatch(m_states[slot],command,mode,result,error))
        return false;

    if(result.part_state_updated) {
        std::array<std::uint8_t,Swp00H8PartEffectState::kSnapshotBytes> bytes{};
        if(!m_states[slot].copy_snapshot(bytes,error)) {
            result={};
            return false;
        }
        std::copy(bytes.begin(),bytes.end(),m_snapshot.records[slot].begin());
    }
    return true;
}

bool Swp00H8PartEffectStateBank::dispatch_for_midi_slot(
    const Swp00PartStateSlotMap& slot_map,std::uint8_t midi_status,
    std::uint8_t routing_tag,const Swp00H8PartEffectCommand& command,
    const Swp00H8PartEffectMode& mode,
    Swp00PartStateSlotSelection& selection,
    Swp00H8PartEffectCommandResult& result,std::string& error) noexcept {
    selection={};
    if(!slot_map.ready()) {
        result={};
        error="QS300 H8 PartState slot map is not loaded";
        return false;
    }
    if(!slot_map.resolve(midi_status,routing_tag,selection)) {
        result={};
        error="QS300 MIDI/routing trailer did not select a PartState slot";
        return false;
    }
    return dispatch_for_slot(selection.slot_index,command,mode,result,error);
}

bool Swp00H8PartEffectStateBank::copy_snapshot(
    Swp00H8PartStateSnapshot& snapshot,std::string& error) const noexcept {
    snapshot={};
    error.clear();
    if(!m_ready || !m_snapshot.ready) {
        error="QS300 H8 PartState effect bank has no active RAM snapshot";
        return false;
    }
    snapshot=m_snapshot;
    return true;
}

bool Swp00H8PartEffectStateBank::scales(
    std::size_t slot,Swp00H8PartEffectScales& result,
    std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready || !m_snapshot.ready) {
        error="QS300 H8 PartState effect bank has no active RAM snapshot";
        return false;
    }
    if(slot>=kSlotCount) {
        error="QS300 H8 PartState slot index must be 0..31";
        return false;
    }
    result=m_states[slot].scales();
    return true;
}

} // namespace qs300
