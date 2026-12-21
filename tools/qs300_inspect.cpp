#include "qs300/bundle.hpp"

#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: qs300_inspect <QS300-reference-bundle-directory>\n";
        return 2;
    }
    const auto result = qs300::inspect_reference_bundle(argv[1]);
    if (!result.ok) {
        std::cerr << "QS300 bundle validation FAILED: " << result.error << '\n';
        return 1;
    }
    const auto& s = result.summary;
    std::cout << "QS300 reference bundle: structurally valid\n"
              << "Wave ROM: " << s.wave_rom_bytes << " bytes, CRC32 " << qs300::hex32(s.wave_rom_crc32) << '\n'
              << "Sample records: " << s.sample_records << '\n'
              << "Voice zones: " << s.voice_zone_records << '\n'
              << "Unique voice selectors: " << s.unique_voices << '\n'
              << "Active voice elements: " << s.active_elements << '\n'
              << "Referenced samples: " << s.resolved_sample_references << '\n'
              << "Note: structural validation only; audio fidelity is not established.\n";
    return 0;
}
