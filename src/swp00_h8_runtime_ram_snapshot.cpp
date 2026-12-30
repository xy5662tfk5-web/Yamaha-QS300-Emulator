#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"
#include "qs300/swp00_h8_part_state_power_on_initializer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace qs300 {
namespace {

constexpr std::uint32_t kGlobalModeAddress=0x60FDC0U;
constexpr std::array<std::uint32_t,4U> kAegElementContextPointerAddresses{{
    0x6115A2U,0x6115A6U,0x6115AAU,0x6115AEU
}};
constexpr std::uint32_t kAegSelectorEnableAddress=0x6115E6U;
constexpr std::uint32_t kState600372Address=0x600372U;
constexpr std::uint32_t kState600373Address=0x600373U;
constexpr std::uint32_t kNormalizedMidiKeyAddress=0x611564U;
constexpr std::uint32_t kVelocityAddress=0x611565U;
constexpr std::uint32_t kAlternateKeyAddress=0x611562U;
constexpr std::uint32_t kGlobalSendModeAddress=0x611C42U;
constexpr std::uint32_t kGlobalModeSelectorAddress=0x611C43U;
constexpr std::uint32_t kVariationCorrectionOffset=0x41U;
constexpr std::uint32_t kExpandedObjectActiveOffset=0x4AU;

std::uint32_t read_be32_from_record(
    const Swp00H8PartStateSnapshot::Record& record,
    std::size_t offset) noexcept {
    return (static_cast<std::uint32_t>(record[offset])<<24U) |
           (static_cast<std::uint32_t>(record[offset+1U])<<16U) |
           (static_cast<std::uint32_t>(record[offset+2U])<<8U) |
           static_cast<std::uint32_t>(record[offset+3U]);
}

bool is_per_key_object_base(std::uint32_t address) noexcept {
    if(address<Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress)
        return false;
    const auto offset=address-
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress;
    return offset%Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride==0U &&
        offset/Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride<
            Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectCount;
}

} // namespace

bool Swp00H8RuntimeRamSnapshot::capture(
    const std::uint8_t* bytes,std::size_t size,
    std::uint32_t base_address,std::string& error) {
    clear();
    error.clear();
    if(bytes==nullptr) {
        error="QS300 H8 RAM snapshot source is null";
        return false;
    }
    if(base_address>0x00FFFFFFU ||
       static_cast<std::uint64_t>(base_address)+
           static_cast<std::uint64_t>(size)>0x01000000ULL) {
        error="QS300 H8 RAM snapshot exceeds the 24-bit address space";
        return false;
    }
    if(size==0U) {
        error="QS300 H8 RAM snapshot is empty";
        return false;
    }

    m_bytes.assign(bytes,bytes+size);
    m_base_address=base_address;
    m_ready=true;
    return true;
}

void Swp00H8RuntimeRamSnapshot::clear() noexcept {
    m_ready=false;
    m_base_address=0U;
    m_bytes.clear();
}

bool Swp00H8RuntimeRamSnapshot::contains(
    std::uint32_t address,std::size_t length) const noexcept {
    if(!m_ready || address<m_base_address)
        return false;
    const auto offset=static_cast<std::uint64_t>(address)-
                      static_cast<std::uint64_t>(m_base_address);
    return offset<=static_cast<std::uint64_t>(m_bytes.size()) &&
        static_cast<std::uint64_t>(length)<=
            static_cast<std::uint64_t>(m_bytes.size())-offset;
}

bool Swp00H8RuntimeRamSnapshot::read_u8(
    std::uint32_t address,std::uint8_t& value) const noexcept {
    value=0U;
    if(!contains(address,1U))
        return false;
    const auto offset=static_cast<std::size_t>(address-m_base_address);
    value=m_bytes[offset];
    return true;
}

bool Swp00H8RuntimeRamSnapshot::copy_part_state(
    Swp00H8PartStateSnapshot& result,std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 RAM snapshot is not loaded";
        return false;
    }

    constexpr auto base=Swp00H8PartStatePowerOnInitializer::kPartStateBaseAddress;
    constexpr auto stride=Swp00H8PartStatePowerOnInitializer::kPartStateStride;
    for(std::size_t slot=0;slot<result.records.size();++slot) {
        const auto address=static_cast<std::uint32_t>(
            base+static_cast<std::uint32_t>(slot)*stride);
        if(!contains(address,Swp00H8PartStateSnapshot::kRecordBytes)) {
            result={};
            error="QS300 H8 RAM image does not contain all 32 complete 0x120-byte PartState records";
            return false;
        }
        const auto offset=static_cast<std::size_t>(address-m_base_address);
        std::copy_n(m_bytes.data()+offset,
                    Swp00H8PartStateSnapshot::kRecordBytes,
                    result.records[slot].begin());
    }
    result.ready=true;
    return true;
}

bool Swp00H8RuntimeRamSnapshot::build_note_event_context(
    const Swp00H8MidiPacket& packet,
    std::uint32_t er3_base_address,
    Swp00H8NoteEventContext& result,
    std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 RAM snapshot is not loaded";
        return false;
    }
    if(!packet.is_note_on()) {
        error="QS300 H8 event context builder requires a positive-velocity Note On packet";
        return false;
    }
    if(packet.part_state_slot.midi_status!=packet.status ||
       packet.part_state_slot.channel_nibble!=
           static_cast<std::uint8_t>(packet.status&0x0FU) ||
       static_cast<std::size_t>(packet.part_state_slot.normalized_index)>=
           Swp00PartStateSlotMap::kTableEntries ||
       static_cast<std::size_t>(packet.part_state_slot.slot_index)>=
           Swp00H8PartStateSnapshot::kSlotCount ||
       packet.part_state_slot.state_address!=
           Swp00PartStateSlotMap::state_address(packet.part_state_slot.slot_index)) {
        error="QS300 H8 packet contains an inconsistent PartState slot selection";
        return false;
    }

    Swp00H8PartStateSnapshot part_state{};
    if(!copy_part_state(part_state,error))
        return false;

    std::uint8_t global_mode=0U;
    std::uint8_t normalized_key=0U;
    std::uint8_t velocity=0U;
    std::uint8_t alternate_key=0U;
    std::uint8_t global_send_mode=0U;
    std::uint8_t global_mode_selector=0U;
    std::uint8_t state_600372=0U;
    std::uint8_t state_600373=0U;
    std::uint8_t variation_correction=0U;
    std::uint8_t expanded_object_active=0U;

    const auto er3_correction_address=static_cast<std::uint64_t>(er3_base_address)+
        static_cast<std::uint64_t>(kVariationCorrectionOffset);
    const auto er3_expanded_address=static_cast<std::uint64_t>(er3_base_address)+
        static_cast<std::uint64_t>(kExpandedObjectActiveOffset);
    if(er3_base_address>0x00FFFFFFU || er3_correction_address>0x00FFFFFFULL ||
       er3_expanded_address>0x00FFFFFFULL) {
        error="QS300 H8 ER3 context address exceeds the 24-bit address space";
        return false;
    }

    if(!read_u8(kGlobalModeAddress,global_mode) ||
       !read_u8(kNormalizedMidiKeyAddress,normalized_key) ||
       !read_u8(kVelocityAddress,velocity) ||
       !read_u8(kAlternateKeyAddress,alternate_key) ||
       !read_u8(kGlobalSendModeAddress,global_send_mode) ||
       !read_u8(kGlobalModeSelectorAddress,global_mode_selector) ||
       !read_u8(kState600372Address,state_600372) ||
       !read_u8(kState600373Address,state_600373) ||
       !read_u8(static_cast<std::uint32_t>(er3_correction_address),variation_correction) ||
       !read_u8(static_cast<std::uint32_t>(er3_expanded_address),expanded_object_active)) {
        error="QS300 H8 RAM image is missing one or more verified note-effect event fields";
        return false;
    }

    const auto slot=static_cast<std::size_t>(packet.part_state_slot.slot_index);
    const auto& part_record=part_state.records[slot];
    const auto per_key_table=read_be32_from_record(part_record,0xC2U);

    Swp00H8NoteEffectPipelineInput input{};
    input.midi_status=packet.status;
    input.routing_tag=packet.routing_tag;
    input.global_mode=global_mode;
    input.normalized_midi_key=normalized_key;
    input.velocity=velocity;
    input.alternate_key=alternate_key;
    input.global_send_mode=global_send_mode;
    input.global_mode_selector=global_mode_selector;
    input.variation_correction_index=variation_correction;
    input.expanded_object_active=expanded_object_active!=0U;
    input.state_600372_is_zero=state_600372==0U;
    input.state_600373_is_zero=state_600373==0U;

    Swp00H8NoteEventContext candidate{};
    candidate.packet=packet;
    candidate.part_state=part_state;
    candidate.pipeline_input=input;

    // Optional factory AEG context capture. Missing pointer or target bytes do
    // not invalidate the already-complete Note Effect context; they simply
    // leave that Element's Release context unavailable.
    std::uint8_t selector_enable=0U;
    const bool selector_enable_available=
        read_u8(kAegSelectorEnableAddress,selector_enable);
    bool any_aeg_context=false;
    if(selector_enable_available) {
        for(std::size_t i=0;i<kAegElementContextPointerAddresses.size();++i) {
            const auto pointer_address=kAegElementContextPointerAddresses[i];
            std::array<std::uint8_t,4U> pointer_bytes{};
            bool pointer_available=true;
            for(std::size_t byte=0;byte<pointer_bytes.size();++byte) {
                if(!read_u8(pointer_address+static_cast<std::uint32_t>(byte),
                            pointer_bytes[byte])) {
                    pointer_available=false;
                    break;
                }
            }
            if(!pointer_available)
                continue;

            const auto context_address=
                (static_cast<std::uint32_t>(pointer_bytes[0U])<<24U) |
                (static_cast<std::uint32_t>(pointer_bytes[1U])<<16U) |
                (static_cast<std::uint32_t>(pointer_bytes[2U])<<8U) |
                static_cast<std::uint32_t>(pointer_bytes[3U]);
            if(context_address==0U || context_address>0x00FFFFFFU)
                continue;

            const auto selector_guard_address=
                static_cast<std::uint64_t>(context_address)+0x01U;
            const auto selector_index_address=
                static_cast<std::uint64_t>(context_address)+0x03U;
            const auto rate_context_address=
                static_cast<std::uint64_t>(context_address)+0x1CU;
            if(selector_guard_address>0x00FFFFFFULL ||
               selector_index_address>0x00FFFFFFULL ||
               rate_context_address>0x00FFFFFFULL)
                continue;

            Swp00H8AegReleaseContext captured{};
            captured.element_context_index=static_cast<std::uint8_t>(i);
            captured.context_address=context_address;
            captured.global_selector_enable=selector_enable;
            // The runtime slot initializer at H8 0x062EA explicitly writes
            // zero to slot +0x4A before the AEG selector runs.
            captured.runtime_selector_override=0U;
            if(!read_u8(static_cast<std::uint32_t>(selector_guard_address),
                        captured.selector_guard) ||
               !read_u8(static_cast<std::uint32_t>(selector_index_address),
                        captured.selector_table_index) ||
               !read_u8(static_cast<std::uint32_t>(rate_context_address),
                        captured.rate_context))
                continue;

            captured.available=true;
            candidate.aeg_release_contexts[i]=captured;
            any_aeg_context=true;
        }
    }
    candidate.aeg_release_context_capture_available=any_aeg_context;

    if(per_key_table!=0U) {
        if(!is_per_key_object_base(per_key_table)) {
            error="QS300 H8 PartState+0xC2 pointer is not one of the four verified per-key object blocks";
            return false;
        }
        Swp00H8PerKeyEffectRecordResolver resolver;
        if(!resolver.capture(m_bytes.data(),m_bytes.size(),m_base_address,
                             per_key_table,candidate.per_key_effect_memory,error))
            return false;
        candidate.per_key_effect_memory_available=true;
    }

    result=std::move(candidate);
    return true;
}

} // namespace qs300
