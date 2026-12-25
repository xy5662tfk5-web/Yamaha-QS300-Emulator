#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

bool Swp00H8RuntimeRamSnapshot::load(
    const std::vector<std::uint8_t>& raw_ram,std::string& error) {
    clear();
    error.clear();
    if(raw_ram.size()!=kRamBytes && raw_ram.size()!=kFullRamImageBytes) {
        error="QS300 H8 RAM capture must be either 0x12000 bytes at 0x600000 or a full 0x612000-byte image at address zero";
        return false;
    }
    if(raw_ram.size()==kFullRamImageBytes) {
        std::copy_n(raw_ram.begin()+static_cast<std::ptrdiff_t>(kRamBaseAddress),
                    kRamBytes,m_ram.begin());
        std::copy_n(raw_ram.begin()+static_cast<std::ptrdiff_t>(kFixedEffectRecordAddress),
                    m_fixed_effect_record_prefix.size(),
                    m_fixed_effect_record_prefix.begin());
        m_fixed_effect_record_available=true;
    } else {
        std::copy(raw_ram.begin(),raw_ram.end(),m_ram.begin());
    }
    m_ready=true;
    return true;
}

void Swp00H8RuntimeRamSnapshot::clear() noexcept {
    m_ready=false;
    m_ram.fill(0U);
    m_fixed_effect_record_prefix.fill(0U);
    m_fixed_effect_record_available=false;
}

bool Swp00H8RuntimeRamSnapshot::contains(
    std::uint32_t address,std::size_t length) const noexcept {
    if(address<kRamBaseAddress) return false;
    const auto offset=static_cast<std::uint64_t>(address)-kRamBaseAddress;
    return offset<=kRamBytes && length<=kRamBytes-static_cast<std::size_t>(offset);
}

std::uint8_t Swp00H8RuntimeRamSnapshot::read8(std::uint32_t address) const noexcept {
    return m_ram[static_cast<std::size_t>(address-kRamBaseAddress)];
}

std::uint32_t Swp00H8RuntimeRamSnapshot::read_be32(
    std::uint32_t address) const noexcept {
    return (static_cast<std::uint32_t>(read8(address))<<24U) |
           (static_cast<std::uint32_t>(read8(address+1U))<<16U) |
           (static_cast<std::uint32_t>(read8(address+2U))<<8U) |
           static_cast<std::uint32_t>(read8(address+3U));
}

std::uint8_t Swp00H8RuntimeRamSnapshot::routing_tag() const noexcept {
    return m_ready ? read8(kRoutingTagAddress) : 0U;
}

bool Swp00H8RuntimeRamSnapshot::copy_part_state_snapshot(
    Swp00H8PartStateSnapshot& snapshot,std::string& error) const noexcept {
    snapshot={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 RAM capture is not loaded";
        return false;
    }
    constexpr auto bytes=Swp00H8PartStateSnapshot::kSlotCount*
                         Swp00H8PartStateSnapshot::kRecordBytes;
    if(!contains(kPartStateBaseAddress,bytes)) {
        error="QS300 H8 RAM capture does not contain the complete 32-slot PartState array";
        return false;
    }
    std::size_t offset=static_cast<std::size_t>(kPartStateBaseAddress-kRamBaseAddress);
    for(auto& record:snapshot.records) {
        std::copy_n(m_ram.begin()+static_cast<std::ptrdiff_t>(offset),
                    record.size(),record.begin());
        offset+=record.size();
    }
    snapshot.ready=true;
    return true;
}

bool Swp00H8RuntimeRamSnapshot::make_note_effect_pipeline_input(
    const Swp00PartStateSlotMap& slot_map,
    const Swp00H8PartStateSnapshot& active_snapshot,
    std::uint8_t midi_status,
    std::uint8_t note_key,
    std::uint8_t velocity,
    Swp00H8NoteEffectPipelineInput& input,
    Swp00H8PerKeyEffectRecordMemorySnapshot& per_key_memory,
    Swp00PartStateSlotSelection& selection,
    std::string& error) const noexcept {
    input={};
    per_key_memory={};
    selection={};
    error.clear();

    if(!m_ready) {
        error="QS300 H8 RAM capture is not loaded";
        return false;
    }
    if(!active_snapshot.ready) {
        error="QS300 active PartState snapshot is not loaded";
        return false;
    }
    if(!slot_map.ready()) {
        error="QS300 H8 PartState slot map is not loaded";
        return false;
    }
    if(note_key>127U || velocity==0U || velocity>127U) {
        error="QS300 H8 note pipeline needs a MIDI key 0..127 and velocity 1..127";
        return false;
    }
    if(!slot_map.resolve(midi_status,routing_tag(),selection)) {
        error="Captured H8 routing tag did not resolve a PartState slot for this note";
        return false;
    }
    if(selection.slot_index>=active_snapshot.records.size()) {
        selection={};
        error="QS300 H8 note pipeline slot is outside the imported 32-record snapshot";
        return false;
    }

    const auto& part=active_snapshot.records[selection.slot_index];
    input.midi_status=midi_status;
    input.routing_tag=routing_tag();
    input.global_mode=read8(kGlobalModeAddress);
    // A standard JUCE Note On supplies the same physical key/velocity fields
    // which H8 stores at 0x611564/0x611565 before PartState velocity shaping.
    // The alternate-key field is the same raw MIDI key for this event; if a
    // future packet decoder supplies a distinct H8 alternate key, it can
    // replace this value explicitly.
    input.normalized_midi_key=note_key;
    input.velocity=velocity;
    input.alternate_key=note_key;
    input.global_send_mode=read8(kGlobalSendModeAddress);
    input.global_mode_selector=read8(kGlobalModeSelectorAddress);
    input.state_600372_is_zero=(read8(kState600372Address)==0U);
    input.state_600373_is_zero=(read8(kState600373Address)==0U);
    input.secondary_effect_record_available=m_fixed_effect_record_available;
    input.secondary_effect_record_prefix=m_fixed_effect_record_prefix;
    // The note-record extension supplies the variation correction metadata
    // and expanded-object presence after the ROM map lookup.
    input.derive_effect_object_state_from_note_record=true;

    const auto global_mode=input.global_mode;
    const auto part_flag_7=part[0x07U];
    const bool per_key_pointer_selected=
        !(global_mode==0U && part_flag_7==1U) &&
        !(global_mode==1U && part_flag_7==1U) &&
        note_key>=Swp00H8PerKeyEffectRecordMemorySnapshot::kFirstAlternateKey &&
        note_key<=Swp00H8PerKeyEffectRecordMemorySnapshot::kLastAlternateKey;
    if(per_key_pointer_selected) {
        const auto pointer=(static_cast<std::uint32_t>(part[0xC2U])<<24U) |
                           (static_cast<std::uint32_t>(part[0xC3U])<<16U) |
                           (static_cast<std::uint32_t>(part[0xC4U])<<8U) |
                           static_cast<std::uint32_t>(part[0xC5U]);
        if(pointer<Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress) {
            selection={};
            input={};
            error="Selected H8 per-key effect table pointer precedes the verified 0x60E9BE object pool";
            return false;
        }
        const auto pool_offset=pointer-
            Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress;
        if(pool_offset%Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride!=0U ||
           pool_offset/Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride>=
               Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectCount ||
           !contains(pointer,Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride)) {
            selection={};
            input={};
            error="Selected H8 per-key effect table does not reference a complete captured 0x500-byte object";
            return false;
        }
        per_key_memory.base_address=pointer;
        const auto offset=static_cast<std::size_t>(pointer-kRamBaseAddress);
        std::size_t cursor=offset;
        for(auto& record:per_key_memory.records) {
            std::copy_n(m_ram.begin()+static_cast<std::ptrdiff_t>(cursor),
                        record.size(),record.begin());
            cursor+=record.size();
        }
        per_key_memory.ready=true;
        input.per_key_effect_record_memory=&per_key_memory;
    }
    return true;
}

bool Swp00H8RuntimeRamSnapshot::make_part_meg_selector_inputs(
    const Swp00PartStateSlotMap& slot_map,
    std::uint8_t midi_status,
    Swp00PartStateSlotSelection& selection,
    Swp00H8PartMegSelectorInputs& inputs,
    std::string& error) const noexcept {
    selection={};
    inputs={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 RAM capture is not loaded";
        return false;
    }
    if(!slot_map.ready()) {
        error="QS300 H8 PartState slot map is not loaded";
        return false;
    }
    if(!slot_map.resolve(midi_status,routing_tag(),selection)) {
        error="Captured H8 routing tag did not resolve a PartState slot for this MIDI status";
        return false;
    }

    Swp00H8PartStateSnapshot snapshot{};
    if(!copy_part_state_snapshot(snapshot,error)) return false;
    inputs.part_state=snapshot.records[selection.slot_index];
    inputs.global_selector_60FDBA=read8(kGlobalSelectorAddress);
    inputs.global_gate_60FDC4=read8(kGlobalGateAddress);
    inputs.global_send_mode_611C42=read8(kGlobalSendModeAddress);
    inputs.global_mode_selector_611C43=read8(kGlobalModeSelectorAddress);
    inputs.update_busy_600344=read8(kUpdateBusyAddress);
    inputs.mode_600352=read8(kChorusModeAddress);
    inputs.source_6002A3=read8(kChorusSourceAddress);

    if(inputs.part_state[0x07U]==0U) {
        const auto pointer=read_be32(selection.state_address+0xBEU);
        if(pointer==0U || !contains(pointer,inputs.voice_descriptor.size())) {
            selection={};
            inputs={};
            error="Captured H8 RAM does not contain the Voice Descriptor referenced by selected PartState+0xBE";
            return false;
        }
        inputs.voice_descriptor_base=pointer;
        const auto offset=static_cast<std::size_t>(pointer-kRamBaseAddress);
        std::copy_n(m_ram.begin()+static_cast<std::ptrdiff_t>(offset),
                    inputs.voice_descriptor.size(),inputs.voice_descriptor.begin());
    }
    return true;
}

} // namespace qs300
