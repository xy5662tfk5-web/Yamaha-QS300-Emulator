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

    constexpr ExpectedRom main0{"xq055e0.ic04", 1048576U};
    constexpr ExpectedRom main1{"xq320e0.ic24", 1048576U};
    constexpr ExpectedRom sub{"xq056e0.ic09", 524288U};
    constexpr ExpectedRom wave0{"xq057c0.ic10", 2097152U};
    constexpr ExpectedRom wave1{"xq058c0.ic11", 2097152U};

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

    if (main_region.size() != 2097152U || sub_rom.size() != 524288U ||
        wave.size() != 4194304U) {
        error = "Assembled QS300 ROM region has an unexpected size";
        clear();
        return false;
    }

    m_main_cpu = std::move(main_region);
    m_sub_cpu = std::move(sub_rom);
    m_wave = std::move(wave);
    m_status.ready = true;
    m_status.main_cpu_crc32 = crc32(m_main_cpu);
    m_status.sub_cpu_crc32 = crc32(m_sub_cpu);
    m_status.wave_rom_crc32 = crc32(m_wave);
    m_status.message =
        "QS300 ROM files loaded; chip sizes and H8 word-swap layout checked. "
        "CRC32 values are diagnostic only; known-good hash manifest is pending.";
    return true;
}

} // namespace qs300
