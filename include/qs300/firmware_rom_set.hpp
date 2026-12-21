#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace qs300 {

struct FirmwareRomStatus {
    bool ready{};
    bool lcd_cgrom_available{};
    // Calculated diagnostics. These values are not compared to a checksum
    // manifest until the exact per-chip MAME hashes are independently loaded.
    std::uint32_t wave_rom_crc32{};
    std::uint32_t main_cpu_crc32{};
    std::uint32_t sub_cpu_crc32{};
    std::string message;
};

// Loads the local QS300 ROM images after checking their documented sizes,
// applies the H8 16-bit word swap, and assembles the SWP00 Wave ROM. CRC32s
// are calculated for diagnostics but are not treated as verified fingerprints.
class FirmwareRomSet final {
public:
    bool load_directory(const std::filesystem::path& directory, std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_status.ready; }
    const FirmwareRomStatus& status() const noexcept { return m_status; }
    const std::vector<std::uint8_t>& main_cpu_rom() const noexcept { return m_main_cpu; }
    const std::vector<std::uint8_t>& sub_cpu_rom() const noexcept { return m_sub_cpu; }
    const std::vector<std::uint8_t>& wave_rom() const noexcept { return m_wave; }
    const std::vector<std::uint8_t>& lcd_cgrom() const noexcept { return m_lcd; }

    // MAME's ROM_LOAD16_WORD_SWAP transform: swap each adjacent byte pair.
    // Returns false for an odd-sized input and leaves it unchanged.
    static bool swap_h8_words(std::vector<std::uint8_t>& bytes) noexcept;

private:
    FirmwareRomStatus m_status{};
    std::vector<std::uint8_t> m_main_cpu;
    std::vector<std::uint8_t> m_sub_cpu;
    std::vector<std::uint8_t> m_wave;
    std::vector<std::uint8_t> m_lcd;
};

} // namespace qs300
