#pragma once

#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_meg_register_file.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// Result of one H8 MEG register-writer call. A nonzero 0x600043 guard
// intentionally suppresses the hardware writes while leaving shadow RAM intact.
struct Swp00H8MegRegisterWriteResult {
    std::size_t words_written{};
    bool skipped_by_update_guard{};
};

// Host-side model of the firmware writers 0x27732 (constant bank) and
// 0x27908 (offset bank). It models their ROM index maps, word order,
// update guard and per-offset base selection; it does not emulate the CPU.
class Swp00H8MegRegisterWriter final {
public:
    static constexpr std::size_t kSubCpuRomBytes = 0x80000U;
    static constexpr std::size_t kOffsetBiasTableAddress = 0x38C48U;
    static constexpr std::size_t kOffsetBiasTableEntries = 0x40U;
    static constexpr std::uint8_t kOffsetBiasNone = 0U;
    static constexpr std::uint8_t kOffsetBias600054 = 1U;
    static constexpr std::uint8_t kOffsetBias600056 = 2U;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    // Mirrors H8 0x27732. index_map is the ER1 byte map; each selected
    // value is fetched from the 192-word 0x600064 shadow bank and written
    // to SWP00 address 0x200 + 2*index (big-endian word).
    bool write_constant_batch(
        const std::uint8_t* index_map, std::size_t count,
        const std::array<std::uint16_t, Swp00MegRegisterFile::kConstantRegisterCount>& shadow,
        std::uint8_t update_guard_600043,
        Swp00MegRegisterFile& registers,
        Swp00H8MegRegisterWriteResult& result,
        std::string& error) const noexcept;

    // Mirrors H8 0x277A6 (used by Variation parameter expansion). This
    // writer additionally exits when RAM 0x600349 is nonzero, independently
    // of the common 0x600043 update guard.
    bool write_conditional_constant_batch(
        const std::uint8_t* index_map, std::size_t count,
        const std::array<std::uint16_t, Swp00MegRegisterFile::kConstantRegisterCount>& shadow,
        std::uint8_t update_guard_600043,
        std::uint8_t update_state_600349,
        Swp00MegRegisterFile& registers,
        Swp00H8MegRegisterWriteResult& result,
        std::string& error) const noexcept;

    // Mirrors H8 0x27908. Each index selects a word in the 64-word
    // 0x6001E4 shadow bank. ROM table 0x38C48 chooses no bias, +0x600054,
    // or +0x600056 before the word is written to 0x180 + 2*index.
    bool write_offset_batch(
        const std::uint8_t* index_map, std::size_t count,
        const std::array<std::uint16_t, Swp00MegRegisterFile::kOffsetRegisterCount>& shadow,
        std::uint16_t state_600054, std::uint16_t state_600056,
        std::uint8_t update_guard_600043,
        Swp00MegRegisterFile& registers,
        Swp00H8MegRegisterWriteResult& result,
        std::string& error) const noexcept;

    const std::array<std::uint8_t, kOffsetBiasTableEntries>&
    offset_bias_table() const noexcept { return m_offset_bias; }

private:
    bool m_ready{};
    std::array<std::uint8_t, kOffsetBiasTableEntries> m_offset_bias{};

    static bool write_word(Swp00MegRegisterFile& registers,
                           std::uint16_t base, std::size_t index,
                           std::uint16_t value) noexcept;
};

} // namespace qs300
