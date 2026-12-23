#include "qs300/factory_voice_bank.hpp"
#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_wave_directory.hpp"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {
void print_hex_byte(std::uint8_t value) {
    std::cout << std::hex << std::uppercase << std::setw(2)
              << std::setfill('0') << static_cast<unsigned>(value)
              << std::dec;
}

void print_hex_word(std::uint32_t value, unsigned width) {
    std::cout << "0x" << std::hex << std::uppercase << std::setw(static_cast<int>(width))
              << std::setfill('0') << value << std::dec;
}

void usage() {
    std::cerr << "Usage: qs300_factory_voice_probe <rom-directory> [voice-slot=1] [midi-note=60]\n";
}
}

int main(int argc, char** argv) {
    if (argc < 2 || argc > 5) {
        usage();
        return 2;
    }

    const std::filesystem::path rom_directory(argv[1]);
    unsigned slot = 1U;
    unsigned note = 60U;
    unsigned velocity = 100U;
    try {
        if (argc >= 3) slot = static_cast<unsigned>(std::stoul(argv[2]));
        if (argc >= 4) note = static_cast<unsigned>(std::stoul(argv[3]));
        if (argc >= 5) velocity = static_cast<unsigned>(std::stoul(argv[4]));
    } catch (...) {
        usage();
        return 2;
    }
    if (slot < 1U || slot > 128U || note > 127U || velocity < 1U || velocity > 127U) {
        usage();
        return 2;
    }

    qs300::FirmwareRomSet firmware;
    std::string error;
    if (!firmware.load_directory(rom_directory, error)) {
        std::cerr << "ROM load failed: " << error << "\n";
        return 1;
    }

    qs300::FactoryVoiceBank factory;
    if (!factory.load(firmware, error)) {
        std::cerr << "Factory Voice ROM parse failed: " << error << "\n";
        return 1;
    }

    qs300::Swp00WaveDirectory waves;
    if (!waves.load(firmware, error)) {
        std::cerr << "AWM2 Wave Number directory parse failed: " << error << "\n";
        return 1;
    }

    const auto* voice = factory.voice(static_cast<std::uint8_t>(slot));
    if (voice == nullptr) {
        std::cerr << "Factory Voice slot not found\n";
        return 1;
    }

    std::cout << "QS300 factory Voice " << static_cast<unsigned>(voice->slot)
              << ": " << voice->name << "\n";
    std::cout << "  Note probe: " << note << "\n";
    std::cout << "  Active Elements: " << voice->elements.size() << "\n";
    std::cout << "  Wave directory: " << waves.summary().wave_group_count
              << " Wave Numbers, " << waves.summary().descriptor_count
              << " descriptors; all groups cover MIDI 0..127\n";

    for (const auto& element : voice->elements) {
        std::cout << "\n  Element " << static_cast<unsigned>(element.number)
                  << " | WN " << element.wave_number
                  << " | element keys " << static_cast<unsigned>(element.note_low)
                  << "-" << static_cast<unsigned>(element.note_high)
                  << " | velocity " << static_cast<unsigned>(element.velocity_low)
                  << "-" << static_cast<unsigned>(element.velocity_high) << "\n";
        std::cout << "    note shift: " << element.note_shift
                  << " | detune: " << element.detune_cents << " cents\n";
        std::cout << "    Address Offset (raw): ";
        print_hex_word(element.address_offset, 4U);
        if (element.address_offset != 0U)
            std::cout << " (not applied: firmware address-offset conversion remains unresolved)";
        std::cout << "\n";

        if (note < element.note_low || note > element.note_high) {
            std::cout << "    not active at the probe note\n";
            continue;
        }
        if (element.velocity_low > 127U || element.velocity_high < 1U) {
            std::cout << "    no valid velocity range\n";
            continue;
        }

        const auto* descriptor = waves.select(element.wave_number,
                                               static_cast<std::uint8_t>(note));
        if (descriptor == nullptr) {
            std::cout << "    ERROR: Wave Number / note did not resolve\n";
            return 1;
        }

        std::cout << "    selected descriptor: " << descriptor->descriptor_index
                  << " | descriptor keys " << static_cast<unsigned>(descriptor->key_low)
                  << "-" << static_cast<unsigned>(descriptor->key_high) << "\n";
        std::cout << "    sample address anchor: ";
        print_hex_word(descriptor->loop_anchor_address, 6U);
        std::cout << " | pre-loop samples: " << descriptor->samples_before_loop
                  << " | loop samples: " << descriptor->loop_samples << "\n";
        std::cout << "    format/control: ";
        print_hex_byte(descriptor->format_control);
        std::cout << " | descriptor byte 13: ";
        print_hex_byte(descriptor->raw[13U]);
        std::cout << " | terminal-key marker: "
                  << (descriptor->terminal_key_marker ? "yes" : "no") << "\n";
        std::cout << "    descriptor bytes: ";
        for (std::size_t i = 0; i < descriptor->raw.size(); ++i) {
            if (i) std::cout << ' ';
            print_hex_byte(descriptor->raw[i]);
        }
        std::cout << "\n";
    }

    std::cout << "\nPitch conversion / envelope-to-register conversion / nonzero "
                 "Address Offset application are not performed by this probe.\n";
    return 0;
}
