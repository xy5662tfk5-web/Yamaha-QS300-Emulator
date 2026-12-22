#include "qs300/q3v_bank_image.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: qs300_q3v_inspect <full-bank.q3v>\n";
        return 2;
    }

    const std::string path = argv[1];
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        std::cerr << "Cannot open Q3V file: " << path << "\n";
        return 2;
    }

    std::vector<std::uint8_t> bytes;
    for (std::istreambuf_iterator<char> it(input), end; it != end; ++it) {
        bytes.push_back(static_cast<std::uint8_t>(
            static_cast<unsigned char>(*it)));
    }
    qs300::Q3VBankImage image;
    std::string error;
    if (!image.load(bytes, error)) {
        std::cerr << "Q3V rejected: " << path << ": " << error << "\n";
        return 1;
    }

    const auto& summary = image.summary();
    std::cout << "Q3V: " << path << "\n"
              << "  file bytes: " << summary.file_size << "\n"
              << "  voices: " << summary.voice_count << "\n"
              << "  Element pool slots: " << summary.element_pool_capacity << "\n"
              << "  active Elements (mask sum): "
              << summary.active_elements_from_voice_masks << "\n"
              << "  voices by Element count: "
              << summary.voices_with_one_element << "/"
              << summary.voices_with_two_elements << "/"
              << summary.voices_with_three_elements << "/"
              << summary.voices_with_four_elements << "\n";

    for (const auto& voice : image.voices()) {
        std::cout << "  [" << static_cast<unsigned>(voice.slot + 1U) << "] "
                  << voice.name << " | mask=0x" << std::hex
                  << static_cast<unsigned>(voice.element_switch_mask) << std::dec
                  << " | Elements=" << static_cast<unsigned>(voice.element_count)
                  << " | Common=0x" << std::hex << voice.common_offset << std::dec
                  << "\n";
    }

    // Deliberately report the pool separately. The current format reader does
    // not claim that pool slot N belongs to voice slot N or resolve any links.
    std::cout << "  Element-to-Voice mapping: unresolved (raw pool only)\n";
    return 0;
}
