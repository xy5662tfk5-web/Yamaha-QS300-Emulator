#pragma once

#include "qs300/firmware_rom_set.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {

struct Swp00MapPageSelectorSummary {
    std::size_t class_table_entries{};
    std::size_t selector_a_entries{};
    std::size_t selector_b_entries{};
    std::uint8_t selector_a_min{};
    std::uint8_t selector_a_max{};
    std::uint8_t selector_b_min{};
    std::uint8_t selector_b_max{};
};

enum class Swp00MapPageSelectorSource : std::uint8_t {
    PrimaryTable,
    SelectorTableA,
    SelectorTableB,
    SelectorTableBDefault
};

// Inputs observed at H8 selector entry 0x06916. lookup_index is read from
// [ER6+3]; the state flags are bytes +1/+2 in a per-indexed state record.
struct Swp00MapPageSelectorContext {
    std::uint8_t lookup_index{};
    std::uint8_t global_mode{};
    std::uint8_t state_flag_1{};
    std::uint8_t state_flag_2{};
};

struct Swp00MapPageSelection {
    std::uint8_t selector{};
    std::uint32_t page_base{};
    Swp00MapPageSelectorSource source{Swp00MapPageSelectorSource::PrimaryTable};
};

// Read-only view of the three 128-byte page-selector tables used by the H8
// routine at 0x06916..0x069CF. resolve() implements the verified branch rules.
class Swp00MapPageSelectorTables final {
public:
    static constexpr std::size_t kRomBytes = 0x80000;
    static constexpr std::size_t kTableBytes = 128;
    static constexpr std::size_t kClassTableOffset = 0x39A02;
    static constexpr std::size_t kSelectorTableAOffset = 0x39A82;
    static constexpr std::size_t kSelectorTableBOffset = 0x39B02;
    static constexpr std::uint32_t kMapBase = 0x3E048;
    static constexpr std::size_t kMapPageCount = 23;
    static constexpr std::uint32_t kMapPageBytes = 0x100;
    static constexpr std::uint32_t kSelectorRamAddress = 0x61165A;
    static constexpr std::uint32_t kMapBaseRamAddress = 0x61165C;
    static constexpr std::uint32_t kGlobalModeRamAddress = 0x60FDC0;
    static constexpr std::uint32_t kPartStateBase = 0x60C5AE;
    static constexpr std::uint32_t kPartStateStride = 0x120;
    static constexpr std::uint32_t kInputStructurePointerRamAddress = 0x611558;
    static constexpr std::size_t kLookupIndexFieldOffset = 3;
    static constexpr std::uint8_t kAlternateSelectorMode = 1;
    static constexpr std::uint8_t kSelectorBDefaultIndex = 127;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& sub_cpu,
                                std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_ready; }
    const Swp00MapPageSelectorSummary& summary() const noexcept { return m_summary; }

    std::uint8_t primary_selector(std::uint8_t index) const noexcept {
        return static_cast<std::size_t>(index) < kTableBytes
            ? m_class_table[index] : 0xFFU;
    }
    // Compatibility accessor retained for existing bank-inspection tools.
    std::uint8_t class_value(std::uint8_t index) const noexcept {
        return primary_selector(index);
    }
    std::uint8_t selector_a(std::uint8_t index) const noexcept {
        return static_cast<std::size_t>(index) < kTableBytes
            ? m_selector_a[index] : 0xFFU;
    }
    std::uint8_t selector_b(std::uint8_t index) const noexcept {
        return static_cast<std::size_t>(index) < kTableBytes
            ? m_selector_b[index] : 0xFFU;
    }

    const std::array<std::uint8_t, kTableBytes>& class_table() const noexcept {
        return m_class_table;
    }
    const std::array<std::uint8_t, kTableBytes>& selector_table_a() const noexcept {
        return m_selector_a;
    }
    const std::array<std::uint8_t, kTableBytes>& selector_table_b() const noexcept {
        return m_selector_b;
    }

    bool resolve(const Swp00MapPageSelectorContext& context,
                 Swp00MapPageSelection& selection) const noexcept;

    static std::uint32_t part_state_address(std::uint8_t state_index) noexcept;
    static bool map_page_base(std::uint8_t selector,
                              std::uint32_t& address) noexcept;

private:
    bool m_ready{};
    Swp00MapPageSelectorSummary m_summary{};
    std::array<std::uint8_t, kTableBytes> m_class_table{};
    std::array<std::uint8_t, kTableBytes> m_selector_a{};
    std::array<std::uint8_t, kTableBytes> m_selector_b{};
};

} // namespace qs300
