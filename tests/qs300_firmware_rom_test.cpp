#include "qs300/firmware_rom_set.hpp"
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

int main() {
    {
        std::vector<std::uint8_t> words{0x11, 0x22, 0x33, 0x44};
        if (!qs300::FirmwareRomSet::swap_h8_words(words)) return EXIT_FAILURE;
        if (words != std::vector<std::uint8_t>{0x22, 0x11, 0x44, 0x33}) return EXIT_FAILURE;
        std::vector<std::uint8_t> odd{0xAA, 0xBB, 0xCC};
        if (qs300::FirmwareRomSet::swap_h8_words(odd)) return EXIT_FAILURE;
        if (odd != std::vector<std::uint8_t>{0xAA, 0xBB, 0xCC}) return EXIT_FAILURE;
    }
    {
        qs300::FirmwareRomSet roms;
        std::string error;
        const auto missing = std::filesystem::temp_directory_path() / "qs300-rom-set-that-does-not-exist";
        if (roms.load_directory(missing, error)) return EXIT_FAILURE;
        if (error.empty() || roms.ready() || !roms.wave_rom().empty()) return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
