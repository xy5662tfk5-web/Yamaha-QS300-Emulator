#include "qs300/swp00_h8_per_key_effect_record_writer.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {
namespace {
std::uint32_t read_be32(const Swp00H8PerKeyEffectRecordWriter::PartStateRecord& state,
                        std::size_t address) noexcept {
    return (static_cast<std::uint32_t>(state[address])<<24U) |
           (static_cast<std::uint32_t>(state[address+1U])<<16U) |
           (static_cast<std::uint32_t>(state[address+2U])<<8U) |
           static_cast<std::uint32_t>(state[address+3U]);
}
}

bool Swp00H8PerKeyEffectRecordWriter::write(
    PartStateRecord& part_state,
    Swp00H8PerKeyEffectRecordMemorySnapshot& memory,
    Swp00H8PerKeyEffectSend send,
    std::uint16_t packed_h8_r0,
    Swp00H8PerKeyEffectRecordWriteResult& result,
    std::string& error) const noexcept {
    result={};
    error.clear();
    const auto key=static_cast<std::uint8_t>(packed_h8_r0&0x00FFU);
    const auto value=static_cast<std::uint8_t>(packed_h8_r0>>8U);
    result.key=key;
    result.value=value;

    if(part_state[0x07U]==0U) {
        result.skipped_by_part_flag=true;
        return true;
    }
    if(key<Swp00H8PerKeyEffectRecordMemorySnapshot::kFirstAlternateKey ||
       key>Swp00H8PerKeyEffectRecordMemorySnapshot::kLastAlternateKey) {
        result.skipped_by_key_range=true;
        return true;
    }

    std::size_t field_offset=0U;
    switch(send) {
    case Swp00H8PerKeyEffectSend::Reverb: field_offset=5U; break;
    case Swp00H8PerKeyEffectSend::Chorus: field_offset=6U; break;
    case Swp00H8PerKeyEffectSend::Variation: field_offset=7U; break;
    default:
        error="QS300 H8 per-key effect writer received an unknown send field";
        return false;
    }
    if(!memory.ready) {
        error="QS300 H8 per-key effect object memory is not available";
        return false;
    }
    const auto pointer=read_be32(part_state,0xC2U);
    if(pointer==0U || pointer!=memory.base_address) {
        error="QS300 H8 per-key effect snapshot does not match PartState+0xC2";
        return false;
    }
    if(pointer<Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress) {
        error="QS300 H8 per-key effect pointer is outside the 0x60E9BE object pool";
        return false;
    }
    const auto pool_offset=pointer-
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress;
    if(pool_offset%Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride!=0U ||
       pool_offset/Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride>=
           Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectCount) {
        error="QS300 H8 per-key effect pointer is not one of the four object blocks";
        return false;
    }

    const auto index=static_cast<std::size_t>(
        key-Swp00H8PerKeyEffectRecordMemorySnapshot::kFirstAlternateKey);
    const auto address=pointer+static_cast<std::uint32_t>(
        index*Swp00H8PerKeyEffectRecordMemorySnapshot::kRecordStride);
    if(address>0x00FFFFFFU) {
        error="QS300 H8 per-key effect record exceeds the 24-bit address space";
        return false;
    }

    memory.records[index][field_offset]=value;
    result.record_index=static_cast<std::uint8_t>(index);
    result.record_address=address;
    result.written=true;
    if(send==Swp00H8PerKeyEffectSend::Reverb) {
        part_state[0xEEU]=value;
        result.part_state_reverb_mirror_written=true;
    }
    return true;
}
} // namespace qs300
