#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_h8_effect_runtime.hpp"
#include "qs300/swp00_h8_midi_packet_parser.hpp"
#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

bool read_file(const std::string& path,std::vector<std::uint8_t>& bytes,
               std::string& error) {
    bytes.clear();
    std::ifstream stream(path,std::ios::binary);
    if(!stream) {
        error="Cannot open input file: "+path;
        return false;
    }
    std::vector<char> raw((std::istreambuf_iterator<char>(stream)),
                           std::istreambuf_iterator<char>());
    if(!stream.good() && !stream.eof()) {
        error="Failed while reading input file: "+path;
        return false;
    }
    bytes.resize(raw.size());
    for(std::size_t i=0;i<raw.size();++i)
        bytes[i]=static_cast<std::uint8_t>(
            static_cast<unsigned char>(raw[i]));
    if(bytes.empty()) {
        error="Input file is empty: "+path;
        return false;
    }
    return true;
}

bool parse_address(const char* text,std::uint32_t& value) {
    try {
        const std::string input(text);
        std::size_t consumed=0U;
        const auto parsed=std::stoul(input,&consumed,0);
        if(consumed!=input.size() || parsed>0x00FFFFFFUL)
            return false;
        value=static_cast<std::uint32_t>(parsed);
        return true;
    } catch(...) {
        return false;
    }
}

void usage() {
    std::cerr
        << "Usage: qs300_h8_note_event_probe <rom-directory> <packet.bin> "
           "<ram.bin> <ram-base> <er3-base>\n"
        << "  packet.bin: one H8 internal frame (MIDI status/data + routing trailer)\n"
        << "  ram.bin: raw H8 RAM bytes, with address origin supplied by ram-base\n"
        << "  addresses: decimal or 0x-prefixed 24-bit values\n";
}

void print_hex(const char* label,std::uint32_t value,unsigned width=6U) {
    std::cout << "  " << label << ": 0x"
              << std::hex << std::uppercase << std::setw(static_cast<int>(width))
              << std::setfill('0') << value << std::dec << "\n";
}

} // namespace

int main(int argc,char** argv) {
    if(argc!=6) {
        usage();
        return 2;
    }

    std::uint32_t ram_base=0U;
    std::uint32_t er3_base=0U;
    if(!parse_address(argv[4],ram_base) || !parse_address(argv[5],er3_base)) {
        usage();
        return 2;
    }

    std::string error;
    qs300::FirmwareRomSet firmware;
    if(!firmware.load_directory(argv[1],error)) {
        std::cerr << "QS300 ROM verification failed: " << error << "\n";
        return 1;
    }

    std::vector<std::uint8_t> packet_bytes;
    std::vector<std::uint8_t> ram_bytes;
    if(!read_file(argv[2],packet_bytes,error) ||
       !read_file(argv[3],ram_bytes,error)) {
        std::cerr << error << "\n";
        return 1;
    }

    qs300::Swp00H8MidiPacketParser parser;
    if(!parser.load(firmware,error)) {
        std::cerr << "H8 packet parser rejected firmware: " << error << "\n";
        return 1;
    }
    qs300::Swp00H8MidiPacket packet{};
    if(!parser.parse(packet_bytes.data(),packet_bytes.size(),packet,error)) {
        std::cerr << "H8 packet rejected: " << error << "\n";
        return 1;
    }
    if(!packet.is_note_on()) {
        std::cerr << "Packet is not a positive-velocity Note On.\n";
        return 1;
    }

    qs300::Swp00H8RuntimeRamSnapshot ram;
    if(!ram.capture(ram_bytes.data(),ram_bytes.size(),ram_base,error)) {
        std::cerr << "H8 RAM capture rejected: " << error << "\n";
        return 1;
    }

    qs300::Swp00H8NoteEventContext context{};
    if(!ram.build_note_event_context(packet,er3_base,context,error)) {
        std::cerr << "H8 event context rejected: " << error << "\n";
        return 1;
    }
    if(context.per_key_effect_memory_available) {
        context.pipeline_input.per_key_effect_record_memory=
            &context.per_key_effect_memory;
    }

    qs300::Swp00H8EffectRuntime runtime;
    if(!runtime.load(firmware,error) ||
       !runtime.load_part_state_snapshot(context.part_state,error)) {
        std::cerr << "H8 effect runtime rejected the capture: " << error << "\n";
        return 1;
    }

    qs300::Swp00H8NoteEffectPipelineResult result{};
    if(!runtime.process_note(context.pipeline_input,result,error)) {
        std::cerr << "H8 note-effect pipeline rejected the event: " << error << "\n";
        return 1;
    }

    std::cout << "QS300 H8 Note On capture probe\n";
    print_hex("MIDI status",packet.status,2U);
    print_hex("routing trailer",packet.routing_tag,2U);
    std::cout << "  MIDI channel (zero-based): "
              << static_cast<unsigned>(packet.channel()) << "\n"
              << "  raw note / velocity: "
              << static_cast<unsigned>(packet.data1) << " / "
              << static_cast<unsigned>(packet.data2) << "\n";
    std::cout << "  PartState slot: "
              << static_cast<unsigned>(packet.part_state_slot.slot_index) << "\n";
    print_hex("PartState address",packet.part_state_slot.state_address);
    std::cout << "  normalized key / alternate key / H8 velocity: "
              << static_cast<unsigned>(context.pipeline_input.normalized_midi_key)
              << " / " << static_cast<unsigned>(context.pipeline_input.alternate_key)
              << " / " << static_cast<unsigned>(context.pipeline_input.velocity) << "\n";
    std::cout << "  per-key RAM object captured: "
              << (context.per_key_effect_memory_available ? "yes" : "no") << "\n";
    if(context.per_key_effect_memory_available)
        print_hex("per-key object base",context.per_key_effect_memory.base_address);

    std::cout << "  note record found: "
              << (result.note_record_found ? "yes" : "no") << "\n";
    if(!result.note_record_found)
        return 0;

    print_hex("primary note-record address",
              result.note_record.primary_record_address);
    print_hex("secondary/effect-record address",
              result.note_record.effect_send_record_address);
    std::cout << "  secondary pointer kind: "
              << static_cast<unsigned>(result.note_record.secondary_pointer_kind)
              << "\n"
              << "  effect-send source is primary ROM: "
              << (result.note_record.effect_send_source_is_primary_record ? "yes" : "no")
              << "\n";
    std::cout << "  H8 note sends (Reverb / Chorus / Variation): "
              << static_cast<unsigned>(result.branches.calculator_input.note_reverb_send)
              << " / "
              << static_cast<unsigned>(result.branches.calculator_input.note_chorus_send)
              << " / "
              << static_cast<unsigned>(result.branches.calculator_input.note_variation_send)
              << "\n"
              << "  dry attenuation path: "
              << static_cast<unsigned>(result.branches.dry_path) << "\n";

    if(!result.attenuation_values_valid) {
        std::cout << "  attenuation: not calculated on this H8 branch\n";
        return 0;
    }

    std::cout << "  AWM2 attenuation registers (Dry / Reverb / Chorus / Variation): "
              << static_cast<unsigned>(result.attenuation.dry_attenuation) << " / "
              << static_cast<unsigned>(result.attenuation.reverb_attenuation) << " / "
              << static_cast<unsigned>(result.attenuation.chorus_attenuation) << " / "
              << static_cast<unsigned>(result.attenuation.variation_attenuation)
              << "\n";
    return 0;
}
