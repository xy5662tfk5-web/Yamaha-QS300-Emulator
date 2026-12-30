#include "qs300/swp00_h8_midi_packet_parser.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void copy(std::vector<std::uint8_t>& rom,std::size_t offset,
          const std::uint8_t* bytes,std::size_t count) {
    for(std::size_t i=0;i<count;++i) rom[offset+i]=bytes[i];
}
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 H8 MIDI packet parser test failed at line %d\\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(x) require_at((x),__LINE__)

std::vector<std::uint8_t> make_rom() {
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
    copy(rom,0x24A0U,forward_code,sizeof(forward_code));
    copy(rom,0x10260U,reverse_code,sizeof(reverse_code));
    copy(rom,0x241AU,queue_status,sizeof(queue_status));
    copy(rom,0x2448U,queue_data1,sizeof(queue_data1));
    copy(rom,0x2482U,queue_data2,sizeof(queue_data2));
    copy(rom,0x249EU,queue_tag,sizeof(queue_tag));
    copy(rom,0x24ACU,extract,sizeof(extract));
    const std::array<std::uint8_t,8U> lengths{{3U,3U,3U,3U,2U,2U,3U,0U}};
    copy(rom,Swp00H8MidiPacketParser::kMidiLengthTableOffset,lengths.data(),lengths.size());
    for(std::size_t i=0;i<32U;++i) {
        rom[0x38C88U+i]=static_cast<std::uint8_t>(i);
        rom[0x38CA8U+i]=static_cast<std::uint8_t>(i);
    }
    return rom;
}
}

int main() {
    using namespace qs300;
    auto rom=make_rom();
    Swp00H8MidiPacketParser parser;
    std::string error;
    REQUIRE(parser.load_normalized_subcpu(rom,error));
    REQUIRE(parser.ready());

    Swp00H8MidiPacket packet{};
    const std::array<std::uint8_t,4U> cc{{0xB8U,0x04U,0x01U,0x02U}};
    REQUIRE(parser.parse(cc.data(),cc.size(),packet,error));
    REQUIRE(packet.status==0xB8U && packet.data1==0x04U && packet.data2==0x01U);
    REQUIRE(packet.has_data2 && packet.midi_byte_count==3U);
    REQUIRE(packet.routing_tag==0x02U);
    REQUIRE(packet.part_state_slot.channel_nibble==8U);
    REQUIRE(packet.part_state_slot.normalized_index==24U);
    REQUIRE(packet.part_state_slot.slot_index==24U);
    REQUIRE(packet.part_state_slot.state_address==0x60E0AEU);

    const std::array<std::uint8_t,3U> program{{0xC8U,0x25U,0x02U}};
    REQUIRE(parser.parse(program.data(),program.size(),packet,error));
    REQUIRE(packet.status==0xC8U && packet.data1==0x25U && !packet.has_data2);
    REQUIRE(packet.data2==0U && packet.routing_tag==0x02U);
    REQUIRE(packet.part_state_slot.slot_index==24U);

    const std::array<std::uint8_t,4U> note_on{{0x98U,0x3CU,0x64U,0x02U}};
    REQUIRE(parser.parse(note_on.data(),note_on.size(),packet,error));
    REQUIRE(packet.is_note_on() && !packet.is_note_off());
    REQUIRE(packet.data1==60U && packet.data2==100U);
    REQUIRE(packet.part_state_slot.slot_index==24U);

    const std::array<std::uint8_t,4U> note_off{{0x88U,0x3CU,0x00U,0x02U}};
    REQUIRE(parser.parse(note_off.data(),note_off.size(),packet,error));
    REQUIRE(packet.is_note_off() && !packet.is_note_on());

    const std::array<std::uint8_t,4U> zero_velocity_note_off{{0x98U,0x3CU,0x00U,0x02U}};
    REQUIRE(parser.parse(zero_velocity_note_off.data(),zero_velocity_note_off.size(),packet,error));
    REQUIRE(packet.is_note_off());

    const std::array<std::uint8_t,4U> tag_three{{0x98U,0x3CU,0x64U,0x03U}};
    REQUIRE(parser.parse(tag_three.data(),tag_three.size(),packet,error));
    REQUIRE(packet.part_state_slot.normalized_index==31U);
    REQUIRE(packet.part_state_slot.slot_index==31U);

    const std::array<std::uint8_t,4U> truncated{{0x98U,0x3CU,0x64U,0x02U}};
    REQUIRE(!parser.parse(truncated.data(),truncated.size()-1U,packet,error));
    REQUIRE(!error.empty());
    const std::array<std::uint8_t,5U> overlong{{0x98U,0x3CU,0x64U,0x02U,0x00U}};
    REQUIRE(!parser.parse(overlong.data(),overlong.size(),packet,error));
    const std::array<std::uint8_t,4U> bad_data{{0x98U,0x3CU,0xF0U,0x02U}};
    REQUIRE(!parser.parse(bad_data.data(),bad_data.size(),packet,error));
    const std::array<std::uint8_t,3U> system_common{{0xF0U,0x01U,0x02U}};
    REQUIRE(!parser.parse(system_common.data(),system_common.size(),packet,error));
    REQUIRE(!parser.parse(nullptr,4U,packet,error));

    auto bad_lengths=rom;
    bad_lengths[Swp00H8MidiPacketParser::kMidiLengthTableOffset+1U]=2U;
    Swp00H8MidiPacketParser bad_table_parser;
    REQUIRE(!bad_table_parser.load_normalized_subcpu(bad_lengths,error));
    REQUIRE(!bad_table_parser.ready());

    auto bad_signature=rom;
    bad_signature[0x249EU]^=1U;
    Swp00H8MidiPacketParser bad_code_parser;
    REQUIRE(!bad_code_parser.load_normalized_subcpu(bad_signature,error));
    REQUIRE(!bad_code_parser.ready());

    return EXIT_SUCCESS;
}
