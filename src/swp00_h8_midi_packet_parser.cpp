#include "qs300/swp00_h8_midi_packet_parser.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {
namespace {

template<std::size_t N>
bool matches(const std::vector<std::uint8_t>& rom,
             std::size_t offset,
             const std::array<std::uint8_t,N>& expected) noexcept {
    return offset <= rom.size() && expected.size() <= rom.size()-offset &&
        std::equal(expected.begin(),expected.end(),
                   rom.begin()+static_cast<std::vector<std::uint8_t>::difference_type>(offset));
}

constexpr std::array<std::uint8_t,10U> kQueueStatusRead{{
    0x17U,0x74U,0x78U,0x40U,0x6AU,0x28U,0x00U,0x61U,0x11U,0x32U
}};
constexpr std::array<std::uint8_t,8U> kQueueData1Read{{
    0x78U,0x40U,0x6AU,0x20U,0x00U,0x61U,0x11U,0x32U
}};
constexpr std::array<std::uint8_t,8U> kQueueData2Read{{
    0x78U,0x40U,0x6AU,0x29U,0x00U,0x61U,0x11U,0x32U
}};
constexpr std::array<std::uint8_t,8U> kQueueRouteTagRead{{
    0x78U,0x40U,0x6AU,0x2CU,0x00U,0x61U,0x11U,0x32U
}};
constexpr std::array<std::uint8_t,4U> kMidiChannelExtraction{{
    0x0CU,0x86U,0xE6U,0x0FU
}};
constexpr std::array<std::uint8_t,88U> kRoutingTransform{{
    0x6AU,0xACU,0x00U,0x61U,0x1FU,0x03U,0x0CU,0x86U,0xE6U,0x0FU,
    0xACU,0x02U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x10U,
    0xACU,0x04U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x06U,
    0xACU,0x03U,0x46U,0x02U,0xF6U,0x1FU,0x0CU,0x6CU,0x17U,0x54U,
    0x17U,0x74U,0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0x88U,
    0x6AU,0xACU,0x00U,0x61U,0x15U,0x61U,0x17U,0x54U,0x79U,0x0CU,
    0x01U,0x20U,0x52U,0xC4U,0x7AU,0x14U,0x00U,0x60U,0xC5U,0xAEU,
    0x01U,0x00U,0x6BU,0xA4U,0x00U,0x61U,0x15U,0x58U,0x6EU,0xC6U,
    0x01U,0x0DU,0x18U,0xCCU,0x00U,0x00U
}};
// The slot-map implementation validates its own complete routing instruction
// window. This shorter signature independently anchors the trailer store.
constexpr std::array<std::uint8_t,6U> kRoutingTagStore{{
    0x6AU,0xACU,0x00U,0x61U,0x1FU,0x03U
}};

} // namespace

bool Swp00H8MidiPacketParser::load(
    const FirmwareRomSet& firmware,std::string& error) {
    if(!firmware.ready()) {
        clear();
        error="QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}

bool Swp00H8MidiPacketParser::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,std::string& error) {
    clear();
    error.clear();
    if(rom.size()!=kRomBytes) {
        error="QS300 H8 MIDI packet parser requires a 512 KiB normalized SubCPU ROM";
        return false;
    }

    const bool parser_signatures_match =
        matches(rom,0x241AU,kQueueStatusRead) &&
        matches(rom,0x2448U,kQueueData1Read) &&
        matches(rom,0x2482U,kQueueData2Read) &&
        matches(rom,0x249EU,kQueueRouteTagRead) &&
        matches(rom,0x24A6U,kRoutingTagStore) &&
        matches(rom,0x24ACU,kMidiChannelExtraction) &&
        matches(rom,0x24A6U,kRoutingTransform);
    if(!parser_signatures_match) {
        error="QS300 H8 MIDI packet parser signatures do not match SubCPU ROM";
        return false;
    }

    constexpr std::array<std::uint8_t,8U> expected_lengths{{
        0x03U,0x03U,0x03U,0x03U,0x02U,0x02U,0x03U,0x00U
    }};
    std::array<std::uint8_t,8U> lengths{};
    std::copy_n(rom.data()+kMidiLengthTableOffset,lengths.size(),lengths.begin());
    if(lengths!=expected_lengths) {
        error="QS300 H8 MIDI event-length table at 0x2F844 does not match verified firmware";
        return false;
    }

    Swp00PartStateSlotMap slot_map;
    if(!slot_map.load_normalized_subcpu(rom,error)) {
        clear();
        return false;
    }

    m_midi_lengths=lengths;
    m_slot_map=slot_map;
    m_ready=true;
    return true;
}

void Swp00H8MidiPacketParser::clear() noexcept {
    m_ready=false;
    m_midi_lengths={};
    m_slot_map.clear();
}

bool Swp00H8MidiPacketParser::parse(
    const std::uint8_t* bytes,
    std::size_t packet_size,
    Swp00H8MidiPacket& result,
    std::string& error) const noexcept {
    result={};
    error.clear();

    if(!m_ready) {
        error="QS300 H8 MIDI packet parser is not loaded from verified SubCPU firmware";
        return false;
    }
    if(bytes==nullptr) {
        error="QS300 H8 MIDI packet is null";
        return false;
    }
    if(packet_size<3U) {
        error="QS300 H8 MIDI packet is shorter than status, data and routing trailer";
        return false;
    }

    const auto status=bytes[0U];
    if(status<0x80U || status>=0xF0U) {
        error="QS300 H8 internal packet parser accepts channel-voice status bytes only";
        return false;
    }

    const auto table_index=static_cast<std::size_t>((status>>4U)&0x07U);
    const auto midi_byte_count=static_cast<std::size_t>(m_midi_lengths[table_index]);
    if(midi_byte_count!=2U && midi_byte_count!=3U) {
        error="QS300 H8 MIDI status class has no supported fixed-length event";
        return false;
    }
    const auto expected_packet_size=midi_byte_count+1U;
    if(packet_size!=expected_packet_size) {
        error="QS300 H8 packet length does not match the H8 MIDI length table plus trailer";
        return false;
    }

    for(std::size_t i=1U;i<midi_byte_count;++i) {
        if(bytes[i]>=0x80U) {
            error="QS300 H8 channel-voice data byte contains a status bit";
            return false;
        }
    }

    Swp00H8MidiPacket candidate{};
    candidate.status=status;
    candidate.data1=bytes[1U];
    candidate.has_data2=midi_byte_count==3U;
    candidate.data2=candidate.has_data2?bytes[2U]:0U;
    candidate.midi_byte_count=static_cast<std::uint8_t>(midi_byte_count);
    candidate.routing_tag=bytes[midi_byte_count];

    if(!m_slot_map.resolve(candidate.status,candidate.routing_tag,
                           candidate.part_state_slot)) {
        error="QS300 H8 packet could not be resolved through the verified PartState slot table";
        return false;
    }

    result=candidate;
    return true;
}

} // namespace qs300
