#include "qs300/swp00_h8_note_effect_pipeline.hpp"
#include "qs300/swp00_h8_effect_runtime.hpp"
#include "qs300/swp00_h8_part_effect_command_dispatcher.hpp"
#include "qs300/swp00_h8_part_effect_state.hpp"
#include "qs300/swp00_h8_per_key_effect_record_writer.hpp"
#include "qs300/swp00_h8_note_on_router.hpp"
#include "qs300/swp00_h8_midi_packet_parser.hpp"
#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 H8 note-effect integration test failed at line %d\\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define require(condition) require_at((condition),__LINE__)
void copy(std::vector<std::uint8_t>& rom, std::size_t offset,
          const std::uint8_t* bytes, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) rom[offset + i] = bytes[i];
}
void put_be32(std::vector<std::uint8_t>& rom,std::size_t offset,std::uint32_t value) {
    rom[offset]=static_cast<std::uint8_t>(value>>24U);
    rom[offset+1U]=static_cast<std::uint8_t>(value>>16U);
    rom[offset+2U]=static_cast<std::uint8_t>(value>>8U);
    rom[offset+3U]=static_cast<std::uint8_t>(value);
}
void put_be16(std::vector<std::uint8_t>& rom, std::size_t offset,
              std::uint16_t value) {
    rom[offset] = static_cast<std::uint8_t>(value >> 8U);
    rom[offset + 1U] = static_cast<std::uint8_t>(value & 0xFFU);
}
void put_ram8(std::vector<std::uint8_t>& ram,std::uint32_t base,
              std::uint32_t address,std::uint8_t value) {
    require_at(address>=base,__LINE__);
    const auto offset=static_cast<std::size_t>(address-base);
    require_at(offset<ram.size(),__LINE__);
    ram[offset]=value;
}

void seed_part_state_power_on(std::vector<std::uint8_t>& rom) {
    // Verified cold-start calls from 0x246: 0x9B8A then 0xBDC4.
    const std::uint8_t startup[]={0x5E,0x00,0x9B,0x8A,0x5E,0x00,0xBD,0xC4};
    const std::uint8_t reset_sidecar[]={0x7A,0x14,0x00,0x60,0xFD,0xCA};
    const std::uint8_t reset_state[]={0x7A,0x00,0x00,0x60,0xC5,0xAE};
    const std::uint8_t reset_stride[]={0x7A,0x10,0x00,0x00,0x01,0x20};
    const std::uint8_t init_state[]={0x7A,0x05,0x00,0x60,0xC5,0xAE};
    const std::uint8_t init_stride[]={0x7A,0x15,0x00,0x00,0x01,0x20};
    const std::uint8_t init_loop[]={
        0x6F,0x65,0xFF,0xEE,0x79,0x25,0x00,0x20,0x58,0xD0,0xFF,0x46
    };
    const std::uint8_t sidecar_base[]={0x7A,0x05,0x00,0x60,0xFD,0xCA};
    const std::uint8_t sidecar_stride[]={0x7A,0x15,0x00,0x00,0x00,0x9A};
    const std::uint8_t mirror_611578[]={
        0x6F,0x65,0xFF,0xEE,0x17,0xF5,0x6E,0x6C,0xFF,
        0xEF,0x78,0x50,0x6A,0xAC,0x00,0x61,0x15,0x78
    };
    const std::uint8_t mirror_611F7B[]={
        0x6E,0x6C,0xFF,0xEF,0x78,0x50,0x6A,0xAC,0x00,0x61,0x1F,0x7B
    };
    copy(rom,0x246U,startup,sizeof(startup));
    copy(rom,0x9B9EU,reset_sidecar,sizeof(reset_sidecar));
    copy(rom,0x9BBEU,reset_state,sizeof(reset_state));
    copy(rom,0x9BDEU,reset_stride,sizeof(reset_stride));
    copy(rom,0xBDD4U,init_state,sizeof(init_state));
    copy(rom,0xBE82U,init_stride,sizeof(init_stride));
    copy(rom,0xBE98U,init_loop,sizeof(init_loop));
    copy(rom,0xBEBCU,sidecar_base,sizeof(sidecar_base));
    copy(rom,0xBFD6U,sidecar_stride,sizeof(sidecar_stride));
    copy(rom,0xBFACU,mirror_611578,sizeof(mirror_611578));
    copy(rom,0xBFC4U,mirror_611F7B,sizeof(mirror_611F7B));
}

void seed_effect_dispatch(std::vector<std::uint8_t>& rom) {
    using Dispatcher=qs300::Swp00H8PartEffectCommandDispatcher;
    using State=qs300::Swp00H8PartEffectState;
    std::copy(Dispatcher::kDispatchCode.begin(),Dispatcher::kDispatchCode.end(),
              rom.begin()+static_cast<std::ptrdiff_t>(Dispatcher::kCodeAddress));

    const std::vector<std::uint8_t> dry{
        0x0C,0x91,0x01,0x00,0x6B,0x20,0x00,0x61,0x15,0x58,0x6E,0x81,0x00,0x11
    };
    const std::vector<std::uint8_t> reverb{
        0x5E,0x02,0xA3,0xEC,0x0C,0x9E,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,
        0x6E,0xDE,0x00,0x13,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,0x6E,0x5D,
        0x00,0xE3,0xAD,0x01,0x46,0x08,0x0C,0xE8,0x5E,0x01,0x88,0xD2,0x40,0x32,
        0x6A,0x2D,0x00,0x61,0x1C,0x42,0x46,0x2A,0x01,0x00,0x6B,0x25,0x00,0x61,
        0x15,0x58,0x6E,0x5D,0x01,0x0D,0x6A,0x2C,0x00,0x61,0x1C,0x43,0x1C,0xCD,
        0x46,0x14,0x6A,0xAE,0x00,0x61,0x1C,0xD3,0x0C,0xE8,0x5E,0x01,0x7B,0x28,
        0xFD,0x01,0x6A,0xAD,0x00,0x61,0x1C,0xD2,0x5E,0x02,0xA3,0xCA,0x54,0x70
    };
    const std::vector<std::uint8_t> variation{
        0x0C,0x91,0x01,0x00,0x6B,0x20,0x00,0x61,0x15,0x58,0x6E,0x81,0x00,0x14
    };
    const std::vector<std::uint8_t> chorus{
        0x5E,0x02,0xA3,0xEC,0x0C,0x9E,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,
        0x6E,0xDE,0x00,0x12,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,0x6E,0x5D,
        0x00,0xE3,0xAD,0x01,0x46,0x08,0x0C,0xE8,0x5E,0x01,0x89,0x42,0x40,0x32,
        0x6A,0x2D,0x00,0x61,0x1C,0x42,0x46,0x2A,0x01,0x00,0x6B,0x25,0x00,0x61,
        0x15,0x58,0x6E,0x5D,0x01,0x0D,0x6A,0x2C,0x00,0x61,0x1C,0x43,0x1C,0xCD,
        0x46,0x14,0x6A,0xAE,0x00,0x61,0x1C,0xD4,0x0C,0xE8,0x5E,0x01,0x7B,0x96,
        0xFD,0x01,0x6A,0xAD,0x00,0x61,0x1C,0xD2,0x5E,0x02,0xA3,0xCA
    };
    copy(rom,State::kDrySetterAddress,dry.data(),dry.size());
    copy(rom,State::kReverbSetterAddress,reverb.data(),reverb.size());
    copy(rom,State::kVariationSetterAddress,variation.data(),variation.size());
    copy(rom,State::kChorusSetterAddress,chorus.data(),chorus.size());

    for(std::size_t i=0;i<Dispatcher::kTableEntries;++i) {
        put_be32(rom,Dispatcher::kNormalTableAddress+i*4U,Dispatcher::kNoopHandler);
        put_be32(rom,Dispatcher::kAlternateTableAddress+i*4U,Dispatcher::kNoopHandler);
    }
    put_be32(rom,Dispatcher::kNormalTableAddress+0x59U*4U,0x02F8AU);
    put_be32(rom,Dispatcher::kNormalTableAddress+0x5AU*4U,0x02EF2U);
    put_be32(rom,Dispatcher::kNormalTableAddress+0x5BU*4U,0x02F22U);
    put_be32(rom,Dispatcher::kNormalTableAddress+0x5DU*4U,0x02F9AU);
    put_be32(rom,Dispatcher::kNormalTableAddress+0x5EU*4U,0x02F8AU);
    put_be32(rom,Dispatcher::kAlternateTableAddress+0x5BU*4U,0x02F22U);
    put_be32(rom,Dispatcher::kAlternateTableAddress+0x5DU*4U,0x02F9AU);
    put_be32(rom,Dispatcher::kAlternateTableAddress+0x5EU*4U,0x02F8AU);
}


}

int main() {
    std::vector<std::uint8_t> rom(0x80000U, 0U);
    seed_part_state_power_on(rom);

    // H8 MIDI status/trailer -> PartState slot.
    const std::uint8_t forward_code[] = {
        0x6A,0x2C,0x00,0x61,0x11,0x32,0x6A,0xAC,0x00,0x61,0x1F,0x03,
        0x0C,0x86,0xE6,0x0F,0xAC,0x02,0x46,0x06,0x86,0x10,0x58,0x00,
        0x00,0x10,0xAC,0x04,0x46,0x06,0x86,0x10,0x58,0x00,0x00,0x06,
        0xAC,0x03,0x46,0x02,0xF6,0x1F,0x0C,0x6C,0x17,0x54,0x17,0x74,
        0x78,0x40,0x6A,0x2C,0x00,0x03,0x8C,0x88,0x6A,0xAC,0x00,0x61,
        0x15,0x61,0x17,0x54,0x79,0x0C,0x01,0x20,0x52,0xC4,0x7A,0x14,
        0x00,0x60,0xC5,0xAE,0x01,0x00,0x6B,0xA4,0x00,0x61,0x15,0x58,
        0x6E,0xC6,0x01,0x0D
    };
    const std::uint8_t reverse_code[] = {
        0x5E,0x02,0xA3,0xEC,0x7A,0x06,0x00,0x60,0xC5,0xAE,0x19,0xDD,
        0x0D,0xD4,0x17,0xF4,0x78,0x40,0x6A,0x2C,0x00,0x03,0x8C,0xA8,
        0x6E,0xEC,0x01,0x0D,0x18,0xCC
    };
    const std::uint8_t queue_status[] =
        {0x17,0x74,0x78,0x40,0x6A,0x28,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_data1[] =
        {0x78,0x40,0x6A,0x20,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_data2[] =
        {0x78,0x40,0x6A,0x29,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_tag[] =
        {0x78,0x40,0x6A,0x2C,0x00,0x61,0x11,0x32};
    const std::uint8_t extract[] = {0x0C,0x86,0xE6,0x0F};
    copy(rom,0x24A0,forward_code,sizeof(forward_code));
    copy(rom,0x10260,reverse_code,sizeof(reverse_code));
    copy(rom,0x241A,queue_status,sizeof(queue_status));
    copy(rom,0x2448,queue_data1,sizeof(queue_data1));
    copy(rom,0x2482,queue_data2,sizeof(queue_data2));
    copy(rom,0x249E,queue_tag,sizeof(queue_tag));
    copy(rom,0x24AC,extract,sizeof(extract));
    for (std::size_t i=0; i<32U; ++i) {
        rom[0x38C88U+i] = static_cast<std::uint8_t>(i);
        rom[0x38CA8U+i] = static_cast<std::uint8_t>(i);
    }

    // H8 page selector and its three table branches.
    const std::uint8_t entry_code[] =
        {0x5E,0x02,0xA3,0xEC,0x0D,0x05,0x0C,0x5B};
    const std::uint8_t input_structure_code[] =
        {0x0C,0x8A,0x01,0x00,0x6B,0x26,0x00,0x61,0x15,0x58};
    const std::uint8_t caller_input_code[] =
        {0x0C,0xA0,0x6E,0x68,0x00,0x03,0x5C,0x00,0xF9,0x84};
    const std::uint8_t mode_dispatch_code[] = {
        0xAB,0x00,0x47,0x8E,0xAB,0x01,0x47,0x9A,
        0xAB,0x02,0x47,0x86,0x40,0xE2
    };
    const std::uint8_t mode_one_flag1_code[] =
        {0x6E,0x6B,0x00,0x01,0xAB,0x7F,0x46,0x18};
    const std::uint8_t mode_one_flag2_code[] =
        {0x6E,0x6B,0x00,0x02,0x46,0x18};
    const std::uint8_t page_base_store_code[] =
        {0x01,0x00,0x6B,0xA3,0x00,0x61,0x16,0x5C};
    const std::uint8_t page_base_code[] = {
        0x79,0x0B,0x00,0x80,0x52,0xB3,0x17,0xF3,
        0x10,0x33,0x7A,0x13,0x00,0x03,0xE0,0x48
    };
    const std::uint8_t class_code[] =
        {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9A,0x02};
    const std::uint8_t selector_a_code[] =
        {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9A,0x82};
    const std::uint8_t selector_b_code[] =
        {0x78,0x30,0x6A,0x2A,0x00,0x03,0x9B,0x02};
    const std::uint8_t selector_b_default[] =
        {0x6A,0x2B,0x00,0x03,0x9B,0x81};
    copy(rom,0x6916,entry_code,sizeof(entry_code));
    copy(rom,0x6E2A,input_structure_code,sizeof(input_structure_code));
    copy(rom,0x6F88,caller_input_code,sizeof(caller_input_code));
    copy(rom,0x69A4,mode_dispatch_code,sizeof(mode_dispatch_code));
    copy(rom,0x6946,mode_one_flag1_code,sizeof(mode_one_flag1_code));
    copy(rom,0x6966,mode_one_flag2_code,sizeof(mode_one_flag2_code));
    copy(rom,0x69C8,page_base_store_code,sizeof(page_base_store_code));
    copy(rom,0x69B8,page_base_code,sizeof(page_base_code));
    copy(rom,0x693C,class_code,sizeof(class_code));
    copy(rom,0x6954,selector_a_code,sizeof(selector_a_code));
    copy(rom,0x6972,selector_b_code,sizeof(selector_b_code));
    copy(rom,0x6984,selector_b_default,sizeof(selector_b_default));
    for (std::size_t i=0; i<128U; ++i) {
        rom[0x39A02U+i] = 0U;
        rom[0x39A82U+i] = 10U;
        rom[0x39B02U+i] = 20U;
    }
    rom[0x39A02U+1U] = 4U;
    rom[0x39A82U+1U] = 21U;
    rom[0x39B02U+1U] = 19U;

    // H8 note-record maps: a complete, aligned 23-page synthetic table.
    for (std::size_t page=0; page<qs300::Swp00NoteRecordMap::kPageCount; ++page) {
        for (std::size_t key=0; key<qs300::Swp00NoteRecordMap::kEntriesPerPage; ++key) {
            const auto record=(page*qs300::Swp00NoteRecordMap::kEntriesPerPage+key)%
                qs300::Swp00NoteRecordMap::kRecordCount;
            put_be16(rom,qs300::Swp00NoteRecordMap::kMapBase+
                page*qs300::Swp00NoteRecordMap::kPageBytes+key*2U,
                static_cast<std::uint16_t>(record*qs300::Swp00NoteRecordMap::kRecordSize));
        }
    }
    constexpr std::size_t record_index=123U;
    const auto record_offset=static_cast<std::uint16_t>(
        record_index*qs300::Swp00NoteRecordMap::kRecordSize);
    put_be16(rom,qs300::Swp00NoteRecordMap::kMapBase+
        4U*qs300::Swp00NoteRecordMap::kPageBytes+60U*2U,record_offset);
    const auto record_address=qs300::Swp00NoteRecordMap::kRecordBase+record_offset;
    rom[record_address+5U]=40U;
    rom[record_address+6U]=50U;
    rom[record_address+7U]=0U;
    rom[record_address+0x10U]=0U;
    rom[record_address+0x11U]=7U;

    seed_effect_dispatch(rom);

    // H8 packet parser's fixed MIDI event byte-count table.
    const std::array<std::uint8_t,8U> midi_lengths{{3U,3U,3U,3U,2U,2U,3U,0U}};
    copy(rom,qs300::Swp00H8MidiPacketParser::kMidiLengthTableOffset,
         midi_lengths.data(),midi_lengths.size());

    // Verified dry/wet/correction LUT regions used by the exact H8 calculator.
    for (std::size_t i=0; i<128U; ++i) {
        const auto attenuation=static_cast<std::uint8_t>(255U-(i*255U)/127U);
        rom[0x2E582U+i]=attenuation;
        rom[0x2E602U+i]=attenuation;
        rom[0x2F1C3U+i]=static_cast<std::uint8_t>((i*3U)&0x1FU);
    }

    qs300::Swp00PartStateSlotMap slot_map;
    qs300::Swp00MapPageSelectorTables page_tables;
    qs300::Swp00NoteRecordMap note_map;
    qs300::Swp00H8PartStateSnapshot part_snapshot{};
    qs300::Swp00H8EffectSendCalculator send_calculator;
    std::string error;
    require(slot_map.load_normalized_subcpu(rom,error));
    require(page_tables.load_normalized_subcpu(rom,error));
    require(note_map.load_normalized_subcpu(rom,error));
    require(send_calculator.load_normalized_subcpu(rom,error));

    // Route MIDI channel 8 + trailer 02 -> normalized index 24 -> PartState slot 24.
    auto& part=part_snapshot.records[24U];
    part[1U]=0U;
    part[2U]=1U;
    part[3U]=1U;
    part[7U]=1U;
    part[0x0CU]=127U;
    part[0x0DU]=64U;
    part[0x11U]=10U;
    part[0x12U]=62U;
    part[0x13U]=71U;
    part[0x14U]=89U;
    // H8 PartState+0xC2 points to the per-key 16-byte effect records.
    part[0xC2U]=0x00U;
    part[0xC3U]=0x60U;
    part[0xC4U]=0xE9U;
    part[0xC5U]=0xBEU;
    part[0xE3U]=0U;
    part[0x10DU]=3U;
    part_snapshot.ready=true;

    qs300::Swp00H8NoteEffectPipeline pipeline;
    qs300::Swp00H8NoteEffectPipelineInput input{};
    input.midi_status=0xB8U;
    input.routing_tag=0x02U;
    input.global_mode=0U;
    input.normalized_midi_key=60U;
    input.velocity=100U;
    input.alternate_key=60U;
    input.global_send_mode=0U;
    input.global_mode_selector=3U;
    input.variation_correction_index=7U;
    input.expanded_object_active=true;
    input.state_600372_is_zero=false;
    input.state_600373_is_zero=false;

    qs300::Swp00H8NoteEffectPipelineResult result{};
    require(pipeline.resolve(slot_map,page_tables,part_snapshot,note_map,
                             send_calculator,input,result,error));
    require(result.note_record_found && result.attenuation_values_valid);
    require(result.part.part_state.slot_index==24U);
    require(result.part.page.selector==4U);
    require(result.part.effect_scales.reverb_scale==71U);
    require(result.part.effect_scales.chorus_scale==62U);
    require(result.note_record.record_reverb_send==40U);
    require(result.note_record.record_chorus_send==50U);
    require(result.note_record.record_variation_send==0U);
    require(result.branches.should_calculate_effect_sends);
    require(result.branches.dry_path==qs300::Swp00H8DryAttenuationPath::RomCurve);
    require(result.attenuation.reverb_curve_index==static_cast<std::uint8_t>(
        (static_cast<std::uint16_t>(40U*71U*2U))>>8U));
    require(result.attenuation.chorus_curve_index==static_cast<std::uint8_t>(
        (static_cast<std::uint16_t>(50U*62U*2U))>>8U));
    require(result.attenuation.variation_curve_index==0U);

    // A secondary per-key 0x6115B6 record must be supplied explicitly.
    part[7U]=2U;
    input.secondary_effect_record_available=false;
    require(!pipeline.resolve(slot_map,page_tables,part_snapshot,note_map,
                              send_calculator,input,result,error));
    require(!error.empty());

    // Extract the selected object from an explicit H8 RAM byte image before
    // exercising the same per-key record reader used by the note pipeline.
    std::vector<std::uint8_t> per_key_ram(
        qs300::Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride,0U);
    qs300::Swp00H8PerKeyEffectRecordMemorySnapshot per_key_memory{};
    qs300::Swp00H8PerKeyEffectRecordResolver per_key_capture;
    require(per_key_capture.capture(
        per_key_ram.data(),per_key_ram.size(),0x0060E9BEU,0x0060E9BEU,
        per_key_memory,error));
    qs300::Swp00H8PerKeyEffectRecordWriter per_key_writer;
    qs300::Swp00H8PerKeyEffectRecordWriteResult write_result{};
    require(per_key_writer.write(part,per_key_memory,qs300::Swp00H8PerKeyEffectSend::Reverb,
        static_cast<std::uint16_t>((17U<<8U)|60U),write_result,error));
    require(write_result.written && write_result.part_state_reverb_mirror_written);
    require(per_key_writer.write(part,per_key_memory,qs300::Swp00H8PerKeyEffectSend::Chorus,
        static_cast<std::uint16_t>((29U<<8U)|60U),write_result,error));
    require(write_result.written && !write_result.part_state_reverb_mirror_written);
    require(per_key_writer.write(part,per_key_memory,qs300::Swp00H8PerKeyEffectSend::Variation,
        static_cast<std::uint16_t>(60U),write_result,error));
    require(write_result.written && per_key_memory.records[47U][7U]==0U);
    input.per_key_effect_record_memory=&per_key_memory;
    require(pipeline.resolve(slot_map,page_tables,part_snapshot,note_map,
                             send_calculator,input,result,error));
    require(result.note_record.effect_send_record_address==
        result.note_record.secondary_record_address);
    require(result.note_record.secondary_record_address==0x0060ECAEU);
    require(result.note_record.secondary_pointer_kind==
        qs300::Swp00H8RecordPointerKind::PerKeyRecordTable);
    require(!result.note_record.effect_send_source_is_primary_record);
    require(result.branches.calculator_input.note_reverb_send==17U);
    require(result.branches.calculator_input.note_chorus_send==29U);
    require(result.attenuation_values_valid);
    require(result.attenuation.reverb_curve_index==static_cast<std::uint8_t>(
        (static_cast<std::uint16_t>(17U*71U*2U))>>8U));
    require(result.attenuation.chorus_curve_index==static_cast<std::uint8_t>(
        (static_cast<std::uint16_t>(29U*62U*2U))>>8U));

    // End-to-end join: parse a real H8 frame, recover its PartState/per-key
    // object from an explicit address-space dump, and feed that generated
    // context back into the exact same note-effect pipeline.
    constexpr std::uint32_t ram_base=0x00600000U;
    constexpr std::uint32_t er3_base=0x00600100U;
    std::vector<std::uint8_t> raw_h8_ram(0x20000U,0U);
    for(std::size_t slot=0;slot<part_snapshot.records.size();++slot) {
        const auto address=0x0060C5AEU+
            static_cast<std::uint32_t>(slot)*0x120U;
        copy(raw_h8_ram,static_cast<std::size_t>(address-ram_base),
             part_snapshot.records[slot].data(),
             part_snapshot.records[slot].size());
    }
    for(std::size_t record=0;record<per_key_memory.records.size();++record) {
        const auto offset=static_cast<std::size_t>(0x0060E9BEU-ram_base)+
            record*qs300::Swp00H8PerKeyEffectRecordMemorySnapshot::kRecordStride;
        copy(raw_h8_ram,offset,per_key_memory.records[record].data(),
             per_key_memory.records[record].size());
    }
    put_ram8(raw_h8_ram,ram_base,0x0060FDC0U,0U);
    put_ram8(raw_h8_ram,ram_base,0x00611564U,60U);
    put_ram8(raw_h8_ram,ram_base,0x00611565U,100U);
    put_ram8(raw_h8_ram,ram_base,0x00611562U,60U);
    put_ram8(raw_h8_ram,ram_base,0x00611C42U,0U);
    put_ram8(raw_h8_ram,ram_base,0x00611C43U,3U);
    put_ram8(raw_h8_ram,ram_base,0x00600372U,1U);
    put_ram8(raw_h8_ram,ram_base,0x00600373U,1U);
    put_ram8(raw_h8_ram,ram_base,er3_base+0x41U,7U);
    put_ram8(raw_h8_ram,ram_base,er3_base+0x4AU,1U);

    qs300::Swp00H8MidiPacketParser packet_parser;
    require(packet_parser.load_normalized_subcpu(rom,error));
    const std::array<std::uint8_t,4U> raw_packet{{0x98U,0x3CU,0x64U,0x02U}};
    qs300::Swp00H8MidiPacket packet{};
    require(packet_parser.parse(raw_packet.data(),raw_packet.size(),packet,error));
    require(packet.is_note_on() && packet.part_state_slot.slot_index==24U);

    qs300::Swp00H8RuntimeRamSnapshot h8_ram_snapshot;
    require(h8_ram_snapshot.capture(raw_h8_ram.data(),raw_h8_ram.size(),ram_base,error));
    qs300::Swp00H8NoteEventContext captured_context{};
    require(h8_ram_snapshot.build_note_event_context(
        packet,er3_base,captured_context,error));
    require(captured_context.per_key_effect_memory_available);
    captured_context.pipeline_input.per_key_effect_record_memory=
        &captured_context.per_key_effect_memory;

    qs300::Swp00H8NoteEffectPipelineResult captured_result{};
    require(pipeline.resolve(slot_map,page_tables,captured_context.part_state,
        note_map,send_calculator,captured_context.pipeline_input,
        captured_result,error));
    require(captured_result.note_record_found &&
            captured_result.attenuation_values_valid);
    require(captured_result.note_record.secondary_pointer_kind==
        qs300::Swp00H8RecordPointerKind::PerKeyRecordTable);
    require(captured_result.branches.calculator_input.note_reverb_send==17U);
    require(captured_result.branches.calculator_input.note_chorus_send==29U);
    require(captured_result.attenuation.reverb_curve_index==
            result.attenuation.reverb_curve_index);
    require(captured_result.attenuation.chorus_curve_index==
            result.attenuation.chorus_curve_index);

    // A nonzero secondary +7 follows H8's dry-mute / Variation path.
    require(per_key_writer.write(part,per_key_memory,qs300::Swp00H8PerKeyEffectSend::Variation,
        static_cast<std::uint16_t>((12U<<8U)|60U),write_result,error));
    require(write_result.written);
    require(pipeline.resolve(slot_map,page_tables,part_snapshot,note_map,
                             send_calculator,input,result,error));
    require(result.branches.selected_record_variation_send==12U);
    require(result.branches.calculator_input.reverb_scale==0U);
    require(result.branches.calculator_input.chorus_scale==0U);
    require(result.attenuation.dry_attenuation==0xFFU);
    require(result.attenuation.variation_curve_index==0x7FU);

    // A mismatched captured RAM base is rejected rather than silently read.
    auto wrong_memory=per_key_memory;
    wrong_memory.base_address=0x0060EEBEU;
    input.per_key_effect_record_memory=&wrong_memory;
    require(!pipeline.resolve(slot_map,page_tables,part_snapshot,note_map,
                              send_calculator,input,result,error));
    require(!error.empty());
    input.per_key_effect_record_memory=&per_key_memory;

    // With no expanded object, H8 skips the wet-send calculations.
    part[7U]=1U;
    input.per_key_effect_record_memory=nullptr;
    input.secondary_effect_record_available=false;
    input.expanded_object_active=false;
    require(pipeline.resolve(slot_map,page_tables,part_snapshot,note_map,
                             send_calculator,input,result,error));
    require(result.note_record_found && !result.attenuation_values_valid);
    require(!result.branches.should_calculate_effect_sends);

    // A 0xFFFF page/key sentinel exits before the effect branch.
    put_be16(rom,qs300::Swp00NoteRecordMap::kMapBase+
        4U*qs300::Swp00NoteRecordMap::kPageBytes+60U*2U,0xFFFFU);
    qs300::Swp00NoteRecordMap no_record_map;
    require(no_record_map.load_normalized_subcpu(rom,error));
    input.expanded_object_active=true;
    require(pipeline.resolve(slot_map,page_tables,part_snapshot,no_record_map,
                             send_calculator,input,result,error));
    require(!result.note_record_found && !result.attenuation_values_valid);

    // Restore the valid page/key entry after the 0xFFFF sentinel test. The
    // unified runtime below loads this same ROM image and must resolve a note.
    put_be16(rom,qs300::Swp00NoteRecordMap::kMapBase+
        4U*qs300::Swp00NoteRecordMap::kPageBytes+60U*2U,record_offset);

    // The unified runtime loads every ROM-backed component, imports a 32-slot
    // PartState image, calculates a note, receives a Reverb parameter command
    // for MIDI channel 8 / route tag 02, and recalculates the same note.
    qs300::Swp00H8EffectRuntime runtime;
    require(runtime.load_normalized_subcpu(rom,error));
    require(runtime.load_part_state_snapshot(part_snapshot,error));

    input.global_send_mode=0U;
    input.expanded_object_active=true;
    part[7U]=1U;
    part[0xE3U]=0U;
    part[0x10DU]=3U;
    part[0x13U]=71U;
    require(runtime.load_part_state_snapshot(part_snapshot,error));

    qs300::Swp00H8NoteEffectPipelineResult before{};
    require(runtime.process_note(input,before,error));
    require(before.attenuation_values_valid);
    require(before.part.part_state.slot_index==24U);
    require(before.attenuation.reverb_curve_index==
        static_cast<std::uint8_t>((static_cast<std::uint16_t>(40U*71U*2U))>>8U));

    qs300::Swp00H8PartEffectMode part_effect_mode{};
    part_effect_mode.global_send_mode=0U;
    part_effect_mode.global_mode_selector=3U;
    qs300::Swp00H8PartEffectCommand command{0x5BU,80U,2U,0U};
    qs300::Swp00PartStateSlotSelection command_slot{};
    qs300::Swp00H8PartEffectCommandResult command_result{};
    require(runtime.dispatch_parameter(0xB8U,0x02U,command,part_effect_mode,
                                        command_slot,command_result,error));
    require(command_slot.slot_index==24U && command_result.part_state_updated);
    require(command_result.write.part_state_offset==0x13U);
    require(command_result.write.update==
        qs300::Swp00H8PartEffectUpdate::ReverbMatchingModeRefresh);

    qs300::Swp00H8NoteEffectPipelineResult after{};
    require(runtime.process_note(input,after,error));
    require(after.attenuation_values_valid);
    require(after.part.effect_scales.reverb_scale==80U);
    require(after.attenuation.reverb_curve_index==
        static_cast<std::uint8_t>((static_cast<std::uint16_t>(40U*80U*2U))>>8U));
    require(after.attenuation.reverb_curve_index!=before.attenuation.reverb_curve_index);

    // The same verified event context automatically enters the H8 pipeline
    // at Note On. This renderer has no loaded voice bank, so the test expects
    // a diagnosed renderer rejection followed by the ordinary note fallback.
    qs300::ReferenceVoiceRenderer note_renderer;
    qs300::Swp00H8NoteOnRouter note_router;
    qs300::Swp00H8NoteOnRouteResult route_result{};
    std::string route_error;
    (void)note_router.note_on(note_renderer,&runtime,&input,7U,60U,100U,
                              44100.0,route_result,route_error);
    require(route_result.pipeline_attempted);
    require(route_result.note_record_found && route_result.attenuation_values_valid);
    require(route_result.fallback_reason==
        qs300::Swp00H8NoteOnFallbackReason::RendererRejected);
    require(route_result.ordinary_note_fallback && !route_result.h8_effects_applied);

    qs300::Swp00H8PartStateSnapshot updated_snapshot{};
    require(runtime.copy_part_state_snapshot(updated_snapshot,error));
    require(updated_snapshot.records[24U][0x13U]==80U);
    require(updated_snapshot.records[25U][0x13U]==0U);
    return EXIT_SUCCESS;
}
