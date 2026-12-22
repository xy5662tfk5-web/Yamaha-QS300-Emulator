#include "qs300/firmware_rom_set.hpp"
#include "qs300/crc32.hpp"

#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

namespace qs300 {
namespace {
struct ExpectedRom {
    const char* filename;
    std::size_t bytes;
    std::uint32_t crc32;
};

bool read_sized(const std::filesystem::path& directory,
                const ExpectedRom& expected,
                std::vector<std::uint8_t>& output,
                std::string& error) {
    const auto path = directory / expected.filename;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "Missing QS300 ROM: " + path.string();
        return false;
    }

    input.seekg(0, std::ios::end);
    const auto end = input.tellg();
    const auto fileSize = static_cast<std::streamoff>(end);
    if (fileSize < 0 || static_cast<std::uint64_t>(fileSize) != expected.bytes) {
        std::ostringstream message;
        message << expected.filename << ": size mismatch (expected "
                << expected.bytes << " bytes, got "
                << (fileSize < 0 ? 0 : static_cast<std::uint64_t>(fileSize)) << ")";
        error = message.str();
        return false;
    }

    std::vector<std::uint8_t> data(expected.bytes);
    input.seekg(0, std::ios::beg);
    input.read(reinterpret_cast<char*>(data.data()),
               static_cast<std::streamsize>(data.size()));
    if (!input) {
        error = std::string("Failed reading QS300 ROM: ") + expected.filename;
        return false;
    }

    const auto actualCrc = crc32(data);
    if (actualCrc != expected.crc32) {
        std::ostringstream message;
        message << expected.filename << ": CRC32 mismatch (expected 0x"
                << std::hex << std::uppercase << expected.crc32 << ", got 0x"
                << actualCrc << ")";
        error = message.str();
        return false;
    }

    output = std::move(data);
    return true;
}
} // namespace

bool FirmwareRomSet::swap_h8_words(std::vector<std::uint8_t>& bytes) noexcept {
    if ((bytes.size() & 1U) != 0U)
        return false;
    for (std::size_t i = 0; i < bytes.size(); i += 2U)
        std::swap(bytes[i], bytes[i + 1U]);
    return true;
}

void FirmwareRomSet::clear() noexcept {
    m_status = {};
    m_main_cpu.clear();
    m_sub_cpu.clear();
    m_wave.clear();
    m_lcd.clear();
}

bool FirmwareRomSet::load_directory(const std::filesystem::path& directory,
                                    std::string& error) {
    clear();
    error.clear();
    std::error_code directoryError;
    if (!std::filesystem::is_directory(directory, directoryError)) {
        error = "QS300 ROM path is not a readable directory: " + directory.string();
        return false;
    }

    constexpr ExpectedRom main0{"xq055e0.ic04", 1048576U, 0xABDBCC1FU};
    constexpr ExpectedRom main1{"xq320e0.ic24", 1048576U, 0x5FE1A151U};
    constexpr ExpectedRom sub{"xq056e0.ic09", 524288U, 0xFF0ED0F9U};
    constexpr ExpectedRom wave0{"xq057c0.ic10", 2097152U, 0xD4ADBC7EU};
    constexpr ExpectedRom wave1{"xq058c0.ic11", 2097152U, 0x7B68F475U};
    constexpr ExpectedRom lcd{"t6963c_0101.bin", 1024U, 0x547D118BU};

    std::vector<std::uint8_t> main_a, main_b, sub_rom, wave_a, wave_b;
    if (!read_sized(directory, main0, main_a, error) ||
        !read_sized(directory, main1, main_b, error) ||
        !read_sized(directory, sub, sub_rom, error) ||
        !read_sized(directory, wave0, wave_a, error) ||
        !read_sized(directory, wave1, wave_b, error)) {
        clear();
        return false;
    }

    if (!swap_h8_words(main_a) || !swap_h8_words(main_b) || !swap_h8_words(sub_rom)) {
        error = "Invalid odd-sized H8 ROM image";
        clear();
        return false;
    }

    std::vector<std::uint8_t> main_region;
    main_region.reserve(main_a.size() + main_b.size());
    main_region.insert(main_region.end(), main_a.begin(), main_a.end());
    main_region.insert(main_region.end(), main_b.begin(), main_b.end());

    std::vector<std::uint8_t> wave;
    wave.reserve(wave_a.size() + wave_b.size());
    wave.insert(wave.end(), wave_a.begin(), wave_a.end());
    wave.insert(wave.end(), wave_b.begin(), wave_b.end());

    const auto main_crc = crc32(main_region);
    const auto sub_crc = crc32(sub_rom);
    const auto wave_crc = crc32(wave);
    if (main_region.size() != 2097152U || sub_rom.size() != 524288U ||
        wave.size() != 4194304U || main_crc != 0x938E8F14U ||
        sub_crc != 0x9E719C4FU || wave_crc != 0x4261C0BCU) {
        error = "Assembled QS300 ROM fingerprint mismatch after MAME word-swap/region assembly";
        clear();
        return false;
    }

    const auto lcd_path = directory / lcd.filename;
    bool has_lcd = false;
    std::vector<std::uint8_t> lcd_rom;
    if (std::filesystem::exists(lcd_path)) {
        if (!read_sized(directory, lcd, lcd_rom, error)) {
            clear();
            return false;
        }
        has_lcd = true;
    }

    m_main_cpu = std::move(main_region);
    m_sub_cpu = std::move(sub_rom);
    m_wave = std::move(wave);
    m_lcd = std::move(lcd_rom);
    m_status.ready = true;
    m_status.lcd_cgrom_available = has_lcd;
    m_status.main_cpu_crc32 = main_crc;
    m_status.sub_cpu_crc32 = sub_crc;
    m_status.wave_rom_crc32 = wave_crc;
    m_status.message = has_lcd
        ? "QS300 CPU, Wave ROM and LCD CGROM CRC32 fingerprints verified"
        : "QS300 CPU and Wave ROM CRC32 fingerprints verified; optional LCD CGROM not found";
    return true;
}

} // namespace qs300
