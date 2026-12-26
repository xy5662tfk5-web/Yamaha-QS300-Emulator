#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"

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

    Swp00H8MidiPacket packet{};
    packet.status=0x98U;
    packet.data1=60U;
    packet.data2=100U;
    packet.has_data2=true;
    packet.routing_tag=0x02U;
    packet.part_state_slot.midi_status=0x98U;
    packet.part_state_slot.channel_nibble=8U;
    packet.part_state_slot.normalized_index=24U;
    packet.part_state_slot.slot_index=24U;
    packet.part_state_slot.state_address=slot_address;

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

    Swp00H8RuntimeRamSnapshot invalid;
    REQUIRE(!invalid.capture(nullptr,ram.size(),ram_base,error));
    REQUIRE(!invalid.ready());

    return EXIT_SUCCESS;
}
