#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"
#include "qs300/swp00_h8_midi_packet_parser.hpp"

#include <cstddef>
#include <array>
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
#define REQUIRE(x) require_at((x),__LINE__)

void write_u8(std::vector<std::uint8_t>& ram,std::uint32_t base,
              std::uint32_t address,std::uint8_t value) {
    REQUIRE(address>=base);
    const auto offset=static_cast<std::size_t>(address-base);
    REQUIRE(offset<ram.size());
    ram[offset]=value;
}
void write_be32(std::vector<std::uint8_t>& ram,std::uint32_t base,
                std::uint32_t address,std::uint32_t value) {
    write_u8(ram,base,address,static_cast<std::uint8_t>(value>>24U));
    write_u8(ram,base,address+1U,static_cast<std::uint8_t>(value>>16U));
    write_u8(ram,base,address+2U,static_cast<std::uint8_t>(value>>8U));
    write_u8(ram,base,address+3U,static_cast<std::uint8_t>(value));
}

void copy_rom(std::vector<std::uint8_t>& rom,std::size_t offset,
              const std::uint8_t* bytes,std::size_t count) {
    for(std::size_t i=0;i<count;++i) rom[offset+i]=bytes[i];
}
std::vector<std::uint8_t> make_parser_rom() {
    using namespace qs300;
    std::vector<std::uint8_t> rom(Swp00H8MidiPacketParser::kRomBytes,0U);
    const std::uint8_t forward_code[]={
        0x6A,0x2C,0x00,0x61,0x11,0x32,0x6A,0xAC,0x00,0x61,0x1F,0x03,
        0x0C,0x86,0xE6,0x0F,0xAC,0x02,0x46,0x06,0x86,0x10,0x58,0x00,
        0x00,0x10,0xAC,0x04,0x46,0x06,0x86,0x10,0x58,0x00,0x00,0x06,
        0xAC,0x03,0x46,0x02,0xF6,0x1F,0x0C,0x6C,0x17,0x54,0x17,0x74,
        0x78,0x40,0x6A,0x2C,0x00,0x03,0x8C,0x88,0x6A,0xAC,0x00,0x61,
        0x15,0x61,0x17,0x54,0x79,0x0C,0x01,0x20,0x52,0xC4,0x7A,0x14,
        0x00,0x60,0xC5,0xAE,0x01,0x00,0x6B,0xA4,0x00,0x61,0x15,0x58,
        0x6E,0xC6,0x01,0x0D
    };
    const std::uint8_t reverse_code[]={
        0x5E,0x02,0xA3,0xEC,0x7A,0x06,0x00,0x60,0xC5,0xAE,0x19,0xDD,
        0x0D,0xD4,0x17,0xF4,0x78,0x40,0x6A,0x2C,0x00,0x03,0x8C,0xA8,
        0x6E,0xEC,0x01,0x0D,0x18,0xCC
    };
    const std::uint8_t queue_status[]={0x17,0x74,0x78,0x40,0x6A,0x28,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_data1[]={0x78,0x40,0x6A,0x20,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_data2[]={0x78,0x40,0x6A,0x29,0x00,0x61,0x11,0x32};
    const std::uint8_t queue_tag[]={0x78,0x40,0x6A,0x2C,0x00,0x61,0x11,0x32};
    const std::uint8_t extract[]={0x0C,0x86,0xE6,0x0F};
    copy_rom(rom,0x24A0U,forward_code,sizeof(forward_code));
    copy_rom(rom,0x10260U,reverse_code,sizeof(reverse_code));
    copy_rom(rom,0x241AU,queue_status,sizeof(queue_status));
    copy_rom(rom,0x2448U,queue_data1,sizeof(queue_data1));
    copy_rom(rom,0x2482U,queue_data2,sizeof(queue_data2));
    copy_rom(rom,0x249EU,queue_tag,sizeof(queue_tag));
    copy_rom(rom,0x24ACU,extract,sizeof(extract));
    const std::array<std::uint8_t,8U> lengths{{3U,3U,3U,3U,2U,2U,3U,0U}};
    copy_rom(rom,Swp00H8MidiPacketParser::kMidiLengthTableOffset,
             lengths.data(),lengths.size());
    for(std::size_t i=0;i<32U;++i) {
        rom[0x38C88U+i]=static_cast<std::uint8_t>(i);
        rom[0x38CA8U+i]=static_cast<std::uint8_t>(i);
    }
    return rom;
}
}

int main() {
    using namespace qs300;
    constexpr std::uint32_t ram_base=0x600000U;
    std::vector<std::uint8_t> ram(0x20000U,0U);

    // The verified H8 status 0x98 with trailer 0x02 selects PartState slot 24.
    constexpr std::uint32_t slot_address=0x60E0AEU;
    write_be32(ram,ram_base,slot_address+0xC2U,0x60E9BEU);

    // Event-register fields consumed by Swp00H8NoteEffectPipeline.
    write_u8(ram,ram_base,0x60FDC0U,3U);
    write_u8(ram,ram_base,0x611564U,60U);
    write_u8(ram,ram_base,0x611565U,93U);
    write_u8(ram,ram_base,0x611562U,59U);
    write_u8(ram,ram_base,0x611C42U,1U);
    write_u8(ram,ram_base,0x611C43U,4U);
    write_u8(ram,ram_base,0x600372U,0U);
    write_u8(ram,ram_base,0x600373U,1U);

    // Four optional per-Element AEG contexts selected by H8 voice setup.
    write_be32(ram,ram_base,0x6115A2U,0x0060F000U);
    write_be32(ram,ram_base,0x6115A6U,0x0060F040U);
    write_be32(ram,ram_base,0x6115AAU,0x0060F080U);
    write_be32(ram,ram_base,0x6115AEU,0x0060F0C0U);
    write_u8(ram,ram_base,0x6115E6U,1U);
    write_u8(ram,ram_base,0x60F001U,0x22U);
    write_u8(ram,ram_base,0x60F003U,7U);
    write_u8(ram,ram_base,0x60F01CU,0x45U);
    write_u8(ram,ram_base,0x60F041U,0x40U);
    write_u8(ram,ram_base,0x60F043U,8U);
    write_u8(ram,ram_base,0x60F05CU,0x3EU);
    write_u8(ram,ram_base,0x60F081U,0x10U);
    write_u8(ram,ram_base,0x60F083U,9U);
    write_u8(ram,ram_base,0x60F09CU,0x48U);
    write_u8(ram,ram_base,0x60F0C1U,0x30U);
    write_u8(ram,ram_base,0x60F0C3U,10U);
    write_u8(ram,ram_base,0x60F0DCU,0x50U);

    constexpr std::uint32_t er3=0x600100U;
    write_u8(ram,ram_base,er3+0x41U,17U);
    write_u8(ram,ram_base,er3+0x4AU,1U);

    // The object table is 0x500 bytes (80 x 0x10), not 79 x 0x10.
    for(std::size_t i=0;i<0x500U;++i)
        ram[static_cast<std::size_t>(0x60E9BEU-ram_base)+i]=
            static_cast<std::uint8_t>((i*7U+3U)&0xFFU);

    Swp00H8RuntimeRamSnapshot snapshot;
    std::string error;
    REQUIRE(snapshot.capture(ram.data(),ram.size(),ram_base,error));
    REQUIRE(snapshot.ready() && snapshot.base_address()==ram_base);
    REQUIRE(snapshot.size()==0x20000U);

    // Decode the H8 internal MIDI event + trailer using the ROM-verified
    // length table and routing transform. The RAM context below consumes
    // this parser-produced PartState selection, not a hand-built slot.
    auto parser_rom=make_parser_rom();
    Swp00H8MidiPacketParser parser;
    REQUIRE(parser.load_normalized_subcpu(parser_rom,error));
    const std::array<std::uint8_t,4U> raw_packet{{0x98U,0x3CU,0x64U,0x02U}};
    Swp00H8MidiPacket packet{};
    REQUIRE(parser.parse(raw_packet.data(),raw_packet.size(),packet,error));
    REQUIRE(packet.is_note_on());
    REQUIRE(packet.part_state_slot.slot_index==24U);

    Swp00H8NoteEventContext context{};
    REQUIRE(snapshot.build_note_event_context(packet,er3,context,error));
    REQUIRE(context.part_state.ready);
    REQUIRE(context.part_state.records[24U][0xC2U]==0x00U);
    REQUIRE(context.part_state.records[24U][0xC3U]==0x60U);
    REQUIRE(context.part_state.records[24U][0xC4U]==0xE9U);
    REQUIRE(context.part_state.records[24U][0xC5U]==0xBEU);
    REQUIRE(context.pipeline_input.per_key_effect_record_memory==nullptr);
    REQUIRE(context.pipeline_input.midi_status==0x98U);
    REQUIRE(context.pipeline_input.routing_tag==0x02U);
    REQUIRE(context.pipeline_input.global_mode==3U);
    REQUIRE(context.pipeline_input.normalized_midi_key==60U);
    REQUIRE(context.pipeline_input.velocity==93U);
    REQUIRE(context.pipeline_input.alternate_key==59U);
    REQUIRE(context.pipeline_input.global_send_mode==1U);
    REQUIRE(context.pipeline_input.global_mode_selector==4U);
    REQUIRE(context.pipeline_input.variation_correction_index==17U);
    REQUIRE(context.pipeline_input.expanded_object_active);
    REQUIRE(context.pipeline_input.state_600372_is_zero);
    REQUIRE(!context.pipeline_input.state_600373_is_zero);
    REQUIRE(context.per_key_effect_memory_available);
    REQUIRE(context.per_key_effect_memory.ready);
    REQUIRE(context.per_key_effect_memory.base_address==0x60E9BEU);
    REQUIRE(context.per_key_effect_memory.records[0U][0U]==3U);
    REQUIRE(context.per_key_effect_memory.records[47U][5U]==
        ram[static_cast<std::size_t>(0x60E9BEU-ram_base)+47U*0x10U+5U]);
    REQUIRE(context.packet.part_state_slot.slot_index==24U);
    REQUIRE(context.aeg_release_context_capture_available);
    REQUIRE(context.aeg_release_contexts[0U].available);
    REQUIRE(context.aeg_release_contexts[0U].element_context_index==0U);
    REQUIRE(context.aeg_release_contexts[0U].context_address==0x60F000U);
    REQUIRE(context.aeg_release_contexts[0U].selector_guard==0x22U);
    REQUIRE(context.aeg_release_contexts[0U].selector_table_index==7U);
    REQUIRE(context.aeg_release_contexts[0U].rate_context==0x45U);
    REQUIRE(context.aeg_release_contexts[0U].global_selector_enable==1U);
    REQUIRE(context.aeg_release_contexts[0U].runtime_selector_override==0U);
    REQUIRE(context.aeg_release_contexts[1U].available);
    REQUIRE(context.aeg_release_contexts[1U].context_address==0x60F040U);
    REQUIRE(context.aeg_release_contexts[1U].selector_guard==0x40U);
    REQUIRE(context.aeg_release_contexts[1U].rate_context==0x3EU);
    REQUIRE(context.aeg_release_contexts[2U].available);
    REQUIRE(context.aeg_release_contexts[3U].available);

    // An incomplete address-space image cannot silently provide partial H8
    // fields or a short per-key object.
    Swp00H8RuntimeRamSnapshot truncated;
    REQUIRE(truncated.capture(ram.data(),0x1000U,ram_base,error));
    Swp00H8NoteEventContext rejected{};
    REQUIRE(!truncated.build_note_event_context(packet,er3,rejected,error));
    REQUIRE(!error.empty());

    Swp00H8NoteEventContext non_note{};
    packet.status=0xB8U;
    REQUIRE(!snapshot.build_note_event_context(packet,er3,non_note,error));

    // Reuse the valid Note On packet while testing a nonzero unsupported
    // PartState+0xC2 pointer. It is not silently ignored or
    // replaced with a primary ROM record.
    packet.status=0x98U;
    auto bad_pointer_ram=ram;
    write_be32(bad_pointer_ram,ram_base,slot_address+0xC2U,0x0060EEBFU);
    Swp00H8RuntimeRamSnapshot bad_pointer_snapshot;
    REQUIRE(bad_pointer_snapshot.capture(
        bad_pointer_ram.data(),bad_pointer_ram.size(),ram_base,error));
    REQUIRE(!bad_pointer_snapshot.build_note_event_context(
        packet,er3,rejected,error));
    REQUIRE(!error.empty());

    // An uncaptured context target remains unavailable, while other
    // fully captured Element contexts survive in the same Note On snapshot.
    auto partial_context_ram=ram;
    write_be32(partial_context_ram,ram_base,0x6115A6U,0x00630000U);
    Swp00H8RuntimeRamSnapshot partial_context_snapshot;
    REQUIRE(partial_context_snapshot.capture(
        partial_context_ram.data(),partial_context_ram.size(),ram_base,error));
    Swp00H8NoteEventContext partial_context{};
    REQUIRE(partial_context_snapshot.build_note_event_context(
        packet,er3,partial_context,error));
    REQUIRE(partial_context.aeg_release_context_capture_available);
    REQUIRE(partial_context.aeg_release_contexts[0U].available);
    REQUIRE(!partial_context.aeg_release_contexts[1U].available);
    REQUIRE(partial_context.aeg_release_contexts[2U].available);

    Swp00H8RuntimeRamSnapshot invalid;
    REQUIRE(!invalid.capture(nullptr,ram.size(),ram_base,error));
    REQUIRE(!invalid.ready());

    return EXIT_SUCCESS;
}
