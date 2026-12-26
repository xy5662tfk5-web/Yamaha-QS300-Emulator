#include "qs300/swp00_h8_per_key_effect_record_resolver.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {

bool Swp00H8PerKeyEffectRecordResolver::capture(
    const std::uint8_t* ram_bytes,
    std::size_t ram_size,
    std::uint32_t ram_base_address,
    std::uint32_t object_base_address,
    Swp00H8PerKeyEffectRecordMemorySnapshot& result,
    std::string& error) const noexcept {
    result={};
    error.clear();

    if(ram_bytes==nullptr) {
        error="QS300 H8 RAM capture has a null source buffer";
        return false;
    }
    if(ram_base_address>0x00FFFFFFU ||
       static_cast<std::uint64_t>(ram_base_address)+
           static_cast<std::uint64_t>(ram_size)>0x01000000ULL) {
        error="QS300 H8 RAM capture exceeds the 24-bit address space";
        return false;
    }
    if(object_base_address<Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress) {
        error="QS300 H8 per-key object address precedes the verified object pool";
        return false;
    }

    const auto pool_offset=object_base_address-
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress;
    if(pool_offset%Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride!=0U ||
       pool_offset/Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride>=
           Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectCount) {
        error="QS300 H8 per-key object address is not one of the four 0x500-byte blocks";
        return false;
    }
    if(object_base_address<ram_base_address) {
        error="QS300 H8 per-key object is below the supplied RAM image base";
        return false;
    }

    const auto source_offset=static_cast<std::uint64_t>(object_base_address)-
                             static_cast<std::uint64_t>(ram_base_address);
    const auto object_bytes=static_cast<std::uint64_t>(
        Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride);
    if(source_offset>static_cast<std::uint64_t>(ram_size) ||
       object_bytes>static_cast<std::uint64_t>(ram_size)-source_offset) {
        error="QS300 H8 RAM image does not contain the complete per-key object block";
        return false;
    }

    Swp00H8PerKeyEffectRecordMemorySnapshot candidate{};
    candidate.base_address=object_base_address;
    for(std::size_t record=0;
        record<Swp00H8PerKeyEffectRecordMemorySnapshot::kStorageRecordCount;
        ++record) {
        const auto record_offset=static_cast<std::size_t>(source_offset)+
            record*Swp00H8PerKeyEffectRecordMemorySnapshot::kRecordStride;
        std::copy_n(ram_bytes+record_offset,
                    Swp00H8PerKeyEffectRecordMemorySnapshot::kRecordStride,
                    candidate.records[record].begin());
    }
    candidate.ready=true;
    result=candidate;
    return true;
}

bool Swp00H8PerKeyEffectRecordResolver::resolve(
    const Swp00H8NoteRecordInput& input,
    const Swp00H8NoteRecordResult& note_record,
    const Swp00H8PerKeyEffectRecordMemorySnapshot& memory,
    Swp00H8PerKeyEffectRecordSelection& result,
    std::string& error) const noexcept {
    result={};
    error.clear();

    if(!note_record.primary_record_found) {
        error="QS300 per-key effect record needs a selected primary note record";
        return false;
    }
    if(note_record.secondary_pointer_kind!=Swp00H8RecordPointerKind::PerKeyRecordTable) {
        error="QS300 selected H8 0x6115B6 pointer is not a per-key record table";
        return false;
    }
    if(!memory.ready) {
        error="QS300 H8 per-key effect memory snapshot is not available";
        return false;
    }
    if(input.per_key_record_table==0U ||
       memory.base_address!=input.per_key_record_table) {
        error="QS300 H8 per-key effect memory base does not match PartState+0xC2";
        return false;
    }
    if(memory.base_address<Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress) {
        error="QS300 H8 per-key effect base precedes the 0x60E9BE object pool";
        return false;
    }
    const auto pool_offset=memory.base_address-
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress;
    if(pool_offset%Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride!=0U ||
       pool_offset/Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride>=
           Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectCount) {
        error="QS300 H8 per-key effect base is not one of the four 0x500-byte object blocks";
        return false;
    }
    if(input.alternate_key<Swp00H8PerKeyEffectRecordMemorySnapshot::kFirstAlternateKey ||
       input.alternate_key>Swp00H8PerKeyEffectRecordMemorySnapshot::kLastAlternateKey) {
        error="QS300 H8 alternate key is outside the 13..91 per-key pointer branch";
        return false;
    }
    if(input.normalized_midi_key<Swp00H8PerKeyEffectRecordMemorySnapshot::kFirstAlternateKey ||
       input.normalized_midi_key>Swp00H8PerKeyEffectRecordMemorySnapshot::kLastAlternateKey) {
        error="QS300 H8 normalized key is outside the captured per-key record table";
        return false;
    }

    const auto index=static_cast<std::size_t>(
        input.normalized_midi_key-
        Swp00H8PerKeyEffectRecordMemorySnapshot::kFirstAlternateKey);
    const auto offset=static_cast<std::uint32_t>(
        index*Swp00H8PerKeyEffectRecordMemorySnapshot::kRecordStride);
    const auto address=memory.base_address+offset;
    if(address>0x00FFFFFFU ||
       memory.base_address>0x00FFFFFFU-
           static_cast<std::uint32_t>(
               Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride)) {
        error="QS300 H8 per-key effect record pointer exceeds the 24-bit H8 address space";
        return false;
    }
    if(note_record.secondary_record_address!=address) {
        error="QS300 H8 note resolver address disagrees with per-key memory selection";
        return false;
    }

    result.address=address;
    result.record_index=static_cast<std::uint8_t>(index);
    std::copy_n(memory.records[index].begin(),result.prefix.size(),
                result.prefix.begin());
    result.resolved=true;
    return true;
}

} // namespace qs300
