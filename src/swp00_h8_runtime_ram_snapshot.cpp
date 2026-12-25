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
    if(raw_ram.size()!=kRamBytes) {
        error="QS300 H8 RAM capture must be exactly 0x12000 bytes for 0x600000..0x611FFF";
        return false;
    }
    std::copy(raw_ram.begin(),raw_ram.end(),m_ram.begin());
    m_ready=true;
    return true;
}

void Swp00H8RuntimeRamSnapshot::clear() noexcept {
    m_ready=false;
    m_ram.fill(0U);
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
