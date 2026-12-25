#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 H8 runtime RAM snapshot test failed at line %d\\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(condition) require_at((condition),__LINE__)

void copy(std::vector<std::uint8_t>& rom,std::size_t offset,
          const std::uint8_t* bytes,std::size_t length) {
    std::copy_n(bytes,length,rom.begin()+static_cast<std::ptrdiff_t>(offset));
}
void write_be32(std::vector<std::uint8_t>& ram,std::size_t offset,std::uint32_t value) {
    ram[offset]=static_cast<std::uint8_t>(value>>24U);
    ram[offset+1U]=static_cast<std::uint8_t>(value>>16U);
    ram[offset+2U]=static_cast<std::uint8_t>(value>>8U);
    ram[offset+3U]=static_cast<std::uint8_t>(value);
}
qs300::Swp00PartStateSlotMap make_slot_map() {
    using namespace qs300;
    std::vector<std::uint8_t> rom(Swp00PartStateSlotMap::kRomBytes,0U);
    constexpr std::array<std::uint8_t,88U> forward{{
        0x6A,0x2C,0x00,0x61,0x11,0x32,0x6A,0xAC,0x00,0x61,0x1F,0x03,
        0x0C,0x86,0xE6,0x0F,0xAC,0x02,0x46,0x06,0x86,0x10,0x58,0x00,
        0x00,0x10,0xAC,0x04,0x46,0x06,0x86,0x10,0x58,0x00,0x00,0x06,
        0xAC,0x03,0x46,0x02,0xF6,0x1F,0x0C,0x6C,0x17,0x54,0x17,0x74,
        0x78,0x40,0x6A,0x2C,0x00,0x03,0x8C,0x88,0x6A,0xAC,0x00,0x61,
        0x15,0x61,0x17,0x54,0x79,0x0C,0x01,0x20,0x52,0xC4,0x7A,0x14,
        0x00,0x60,0xC5,0xAE,0x01,0x00,0x6B,0xA4,0x00,0x61,0x15,0x58,
        0x6E,0xC6,0x01,0x0D
    }};
    constexpr std::array<std::uint8_t,30U> reverse{{
        0x5E,0x02,0xA3,0xEC,0x7A,0x06,0x00,0x60,0xC5,0xAE,0x19,0xDD,
        0x0D,0xD4,0x17,0xF4,0x78,0x40,0x6A,0x2C,0x00,0x03,0x8C,0xA8,
        0x6E,0xEC,0x01,0x0D,0x18,0xCC
    }};
    constexpr std::array<std::uint8_t,10U> status{{0x17,0x74,0x78,0x40,0x6A,0x28,0x00,0x61,0x11,0x32}};
    constexpr std::array<std::uint8_t,8U> data1{{0x78,0x40,0x6A,0x20,0x00,0x61,0x11,0x32}};
    constexpr std::array<std::uint8_t,8U> data2{{0x78,0x40,0x6A,0x29,0x00,0x61,0x11,0x32}};
    constexpr std::array<std::uint8_t,8U> tag{{0x78,0x40,0x6A,0x2C,0x00,0x61,0x11,0x32}};
    constexpr std::array<std::uint8_t,4U> extract{{0x0C,0x86,0xE6,0x0F}};
    copy(rom,0x24A0U,forward.data(),forward.size());
    copy(rom,0x10260U,reverse.data(),reverse.size());
    copy(rom,0x241AU,status.data(),status.size());
    copy(rom,0x2448U,data1.data(),data1.size());
    copy(rom,0x2482U,data2.data(),data2.size());
    copy(rom,0x249EU,tag.data(),tag.size());
    copy(rom,0x24ACU,extract.data(),extract.size());
    for(std::size_t i=0;i<32U;++i) rom[0x38C88U+i]=static_cast<std::uint8_t>(i);
    rom[0x38C88U]=1U;
    for(std::size_t i=1;i<9U;++i) rom[0x38C88U+i]=static_cast<std::uint8_t>(i+1U);
    rom[0x38C88U+9U]=0U;
    for(std::size_t i=0;i<32U;++i)
        rom[0x38CA8U+rom[0x38C88U+i]]=static_cast<std::uint8_t>(i);
    Swp00PartStateSlotMap map;
    std::string error;
    REQUIRE(map.load_normalized_subcpu(rom,error));
    return map;
}
} // namespace

int main() {
    using namespace qs300;
    Swp00H8RuntimeRamSnapshot capture;
    std::string error;
    std::vector<std::uint8_t> ram(Swp00H8RuntimeRamSnapshot::kRamBytes,0U);
    const auto to_offset=[](std::uint32_t address) {
        return static_cast<std::size_t>(address-Swp00H8RuntimeRamSnapshot::kRamBaseAddress);
    };

    // Seed distinct values in all 32 records; only the selected record is
    // returned to the MEG resolver.
    for(std::size_t slot=0;slot<32U;++slot) {
        const auto address=Swp00H8RuntimeRamSnapshot::kPartStateBaseAddress+
            static_cast<std::uint32_t>(slot*Swp00H8PartStateSnapshot::kRecordBytes);
        const auto offset=to_offset(address);
        ram[offset+0x07U]=1U;
        ram[offset+0x0BU]=static_cast<std::uint8_t>(50U+slot);
        ram[offset+0x0EU]=static_cast<std::uint8_t>(64U+slot);
        ram[offset+0x0FU]=static_cast<std::uint8_t>(80U+slot);
        ram[offset+0x10U]=static_cast<std::uint8_t>(90U+slot);
        ram[offset+0x7AU]=0x40U;
        ram[offset+0x10DU]=0x5AU;
    }

    ram[to_offset(Swp00H8RuntimeRamSnapshot::kRoutingTagAddress)]=0U;
    ram[to_offset(Swp00H8RuntimeRamSnapshot::kGlobalSelectorAddress)]=0x31U;
    ram[to_offset(Swp00H8RuntimeRamSnapshot::kGlobalGateAddress)]=1U;
    ram[to_offset(Swp00H8RuntimeRamSnapshot::kGlobalSendModeAddress)]=0U;
    ram[to_offset(Swp00H8RuntimeRamSnapshot::kGlobalModeSelectorAddress)]=0x5AU;
    ram[to_offset(Swp00H8RuntimeRamSnapshot::kUpdateBusyAddress)]=0U;
    ram[to_offset(Swp00H8RuntimeRamSnapshot::kChorusModeAddress)]=0x43U;
    ram[to_offset(Swp00H8RuntimeRamSnapshot::kChorusSourceAddress)]=0x22U;

    REQUIRE(capture.load(ram,error));
    REQUIRE(capture.ready());
    REQUIRE(capture.routing_tag()==0U);

    Swp00H8PartStateSnapshot state{};
    REQUIRE(capture.copy_part_state_snapshot(state,error));
    REQUIRE(state.ready && state.records.size()==32U);
    REQUIRE(state.records[0][0x0BU]==50U);
    REQUIRE(state.records[1][0x0BU]==51U);
    REQUIRE(state.records[31][0x10U]==121U);

    auto slot_map=make_slot_map();
    Swp00PartStateSlotSelection selection{};
    Swp00H8PartMegSelectorInputs inputs{};
    REQUIRE(capture.make_part_meg_selector_inputs(
        slot_map,0x90U,selection,inputs,error));
    REQUIRE(selection.slot_index==1U);
    REQUIRE(selection.state_address==Swp00PartStateSlotMap::state_address(1U));
    REQUIRE(inputs.part_state[0x0BU]==51U);
    REQUIRE(inputs.part_state[0x0EU]==65U);
    REQUIRE(inputs.part_state[0x0FU]==81U);
    REQUIRE(inputs.part_state[0x10U]==91U);
    REQUIRE(inputs.global_selector_60FDBA==0x31U);
    REQUIRE(inputs.global_gate_60FDC4==1U);
    REQUIRE(inputs.global_send_mode_611C42==0U);
    REQUIRE(inputs.global_mode_selector_611C43==0x5AU);
    REQUIRE(inputs.update_busy_600344==0U);
    REQUIRE(inputs.mode_600352==0x43U);
    REQUIRE(inputs.source_6002A3==0x22U);

    // The per-note path consumes the same current snapshot and extracts the
    // selected 0x500-byte secondary-object block only when H8's pointer branch
    // actually selects PartState+0xC2.
    auto note_snapshot=state;
    auto& note_part=note_snapshot.records[1U];
    note_part[0x07U]=0U; // not the global-mode-0 primary-record alias branch
    note_part[0xC2U]=0x00U;
    note_part[0xC3U]=0x60U;
    note_part[0xC4U]=0xE9U;
    note_part[0xC5U]=0xBEU;
    constexpr std::uint32_t per_key_base=0x60E9BEU;
    const auto per_key_offset=to_offset(per_key_base);
    ram[per_key_offset+47U*0x10U+5U]=17U;
    ram[per_key_offset+47U*0x10U+6U]=29U;
    ram[per_key_offset+47U*0x10U+7U]=0U;
    Swp00H8RuntimeRamSnapshot note_capture;
    REQUIRE(note_capture.load(ram,error));
    Swp00H8NoteEffectPipelineInput note_input{};
    Swp00H8PerKeyEffectRecordMemorySnapshot per_key_memory{};
    REQUIRE(note_capture.make_note_effect_pipeline_input(
        slot_map,note_snapshot,0x90U,60U,100U,note_input,per_key_memory,
        selection,error));
    REQUIRE(selection.slot_index==1U);
    REQUIRE(note_input.global_mode==0U);
    REQUIRE(note_input.normalized_midi_key==60U);
    REQUIRE(note_input.velocity==100U);
    REQUIRE(note_input.alternate_key==60U);
    REQUIRE(note_input.state_600372_is_zero);
    REQUIRE(note_input.state_600373_is_zero);
    REQUIRE(note_input.derive_effect_object_state_from_note_record);
    REQUIRE(note_input.per_key_effect_record_memory==&per_key_memory);
    REQUIRE(per_key_memory.ready && per_key_memory.base_address==per_key_base);
    REQUIRE(per_key_memory.records[47U][5U]==17U);
    REQUIRE(per_key_memory.records[47U][6U]==29U);

    // A full linear H8 RAM image also contains the fixed 0x2198 secondary
    // effect object used when global mode is 1, PartState+7 is not 1, and key is outside 13..91.
    std::vector<std::uint8_t> full_ram(Swp00H8RuntimeRamSnapshot::kFullRamImageBytes,0U);
    std::copy(ram.begin(),ram.end(),
              full_ram.begin()+static_cast<std::ptrdiff_t>(
                  Swp00H8RuntimeRamSnapshot::kRamBaseAddress));
    full_ram[Swp00H8RuntimeRamSnapshot::kGlobalModeAddress]=1U;
    full_ram[0x2198U+5U]=22U;
    full_ram[0x2198U+6U]=33U;
    full_ram[0x2198U+7U]=44U;
    Swp00H8RuntimeRamSnapshot full_capture;
    REQUIRE(full_capture.load(full_ram,error));
    auto fixed_snapshot=state;
    fixed_snapshot.records[1U][0x07U]=0U;
    Swp00H8NoteEffectPipelineInput fixed_input{};
    Swp00H8PerKeyEffectRecordMemorySnapshot unused_per_key{};
    REQUIRE(full_capture.make_note_effect_pipeline_input(
        slot_map,fixed_snapshot,0x90U,100U,100U,fixed_input,unused_per_key,
        selection,error));
    REQUIRE(fixed_input.global_mode==1U);
    REQUIRE(fixed_input.alternate_key==100U); // Outside the 13..91 per-key range.
    REQUIRE(fixed_input.secondary_effect_record_available);
    REQUIRE(fixed_input.secondary_effect_record_prefix[5U]==22U);
    REQUIRE(fixed_input.secondary_effect_record_prefix[6U]==33U);
    REQUIRE(fixed_input.secondary_effect_record_prefix[7U]==44U);

    // The descriptor pointer in PartState +0xBE must be independently valid.
    // Descriptor path: slot 1 now points to a descriptor inside this same
    // captured RAM window. The parser preserves the exact base and 0x20 bytes.
    constexpr std::uint32_t descriptor=0x600500U;
    const auto selected=to_offset(Swp00H8RuntimeRamSnapshot::kPartStateBaseAddress+
        Swp00PartStateSlotMap::kStateStride);
    ram[selected+0x07U]=0U;
    write_be32(ram,selected+0xBEU,descriptor);
    ram[to_offset(descriptor)+0x1EU]=0x2AU;
    Swp00H8RuntimeRamSnapshot descriptor_capture;
    REQUIRE(descriptor_capture.load(ram,error));
    REQUIRE(descriptor_capture.make_part_meg_selector_inputs(
        slot_map,0x90U,selection,inputs,error));
    REQUIRE(inputs.voice_descriptor_base==descriptor);
    REQUIRE(inputs.voice_descriptor[0x1EU]==0x2AU);

    // A pointer outside the imported RAM window is rejected, never guessed.
    write_be32(ram,selected+0xBEU,0x700000U);
    Swp00H8RuntimeRamSnapshot invalid_descriptor;
    REQUIRE(invalid_descriptor.load(ram,error));
    REQUIRE(!invalid_descriptor.make_part_meg_selector_inputs(
        slot_map,0x90U,selection,inputs,error));
    REQUIRE(!error.empty());

    auto wrong_size=ram;
    wrong_size.pop_back();
    Swp00H8RuntimeRamSnapshot invalid_size;
    REQUIRE(!invalid_size.load(wrong_size,error));
    REQUIRE(!invalid_size.ready());

    return EXIT_SUCCESS;
}
