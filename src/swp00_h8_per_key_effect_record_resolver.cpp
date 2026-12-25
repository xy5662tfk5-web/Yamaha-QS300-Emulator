#include "qs300/swp00_h8_per_key_effect_record_resolver.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {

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
