#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_note_record_map.hpp"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>

namespace {
void usage() {
    std::cerr << "Usage: qs300_note_record_probe <rom-directory> <map-page> <key-index>\n";
}
}

int main(int argc, char** argv) {
    if (argc != 4) {
        usage();
        return 2;
    }

    unsigned page = 0U;
    unsigned key = 0U;
    try {
        page = static_cast<unsigned>(std::stoul(argv[2]));
        key = static_cast<unsigned>(std::stoul(argv[3]));
    } catch (...) {
        usage();
        return 2;
    }
    if (page >= qs300::Swp00NoteRecordMap::kPageCount || key > 127U) {
        usage();
        return 2;
    }

    qs300::FirmwareRomSet firmware;
    std::string error;
    if (!firmware.load_directory(std::filesystem::path(argv[1]), error)) {
        std::cerr << "ROM load failed: " << error << "\n";
        return 1;
    }

    qs300::Swp00NoteRecordMap map;
    if (!map.load(firmware, error)) {
        std::cerr << "Note record map failed: " << error << "\n";
        return 1;
    }

    std::uint16_t record_index = 0;
    if (!map.lookup(static_cast<std::uint8_t>(page),
                    static_cast<std::uint8_t>(key), record_index)) {
        std::cout << "No sample record for map page " << page
                  << ", key index " << key << " (0xFFFF entry)\n";
        return 0;
    }

    const auto* record = map.select(static_cast<std::uint8_t>(page),
                                    static_cast<std::uint8_t>(key));
    if (record == nullptr) {
        std::cerr << "Resolved record is unavailable\n";
        return 1;
    }

    const auto record_address = qs300::Swp00NoteRecordMap::kRecordBase +
        static_cast<std::size_t>(record_index) * qs300::Swp00NoteRecordMap::kRecordSize;
    std::cout << "QS300 note-index record lookup\n"
              << "  map page: " << page << " (selector meaning still unresolved)\n"
              << "  key index: " << key << "\n"
              << "  16-bit relative offset: 0x" << std::hex
              << map.entries()[page * 128U + key].relative_offset << std::dec << "\n"
              << "  record index: " << record_index << "\n"
              << "  ROM address: 0x" << std::hex << record_address << std::dec << "\n"
              << "  raw 30-byte record:\n    ";
    for (std::size_t i = 0; i < record->raw.size(); ++i) {
        if (i != 0U && (i % 10U) == 0U) std::cout << "\n    ";
        std::cout << std::hex << std::uppercase << std::setw(2)
                  << std::setfill('0') << static_cast<unsigned>(record->raw[i]);
        if (i + 1U < record->raw.size()) std::cout << ' ';
    }
    std::cout << std::dec << "\n";
    std::cout << "  bytes 0..18: opaque prefix; bytes 19..28: candidate sample metadata; "
                 "byte 29: opaque trailer\n";
    return 0;
}
