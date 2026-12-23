#include "qs300/swp00_map_page_selector.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {
namespace {
bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}

constexpr std::array<std::uint8_t, 8> kClassLookupInstruction{{
    0x78U, 0x30U, 0x6AU, 0x2AU, 0x00U, 0x03U, 0x9AU, 0x02U
}};
constexpr std::array<std::uint8_t, 8> kSelectorAInstruction{{
    0x78U, 0x30U, 0x6AU, 0x2AU, 0x00U, 0x03U, 0x9AU, 0x82U
}};
constexpr std::array<std::uint8_t, 8> kSelectorBInstruction{{
    0x78U, 0x30U, 0x6AU, 0x2AU, 0x00U, 0x03U, 0x9BU, 0x02U
}};
constexpr std::array<std::uint8_t, 6> kSelectorBDefaultInstruction{{
    0x6AU, 0x2BU, 0x00U, 0x03U, 0x9BU, 0x81U
}};
constexpr std::array<std::uint8_t, 16> kPageBaseCalculation{{
    0x79U, 0x0BU, 0x00U, 0x80U, 0x52U, 0xB3U, 0x17U, 0xF3U,
    0x10U, 0x33U, 0x7AU, 0x13U, 0x00U, 0x03U, 0xE0U, 0x48U
}};

bool same_bytes(const std::vector<std::uint8_t>& rom, std::size_t offset,
                const std::uint8_t* expected, std::size_t length) {
    return offset <= rom.size() && length <= rom.size() - offset &&
           std::equal(expected, expected + length, rom.begin() +
                      static_cast<std::vector<std::uint8_t>::difference_type>(offset));
}
} // namespace

bool Swp00MapPageSelectorTables::load(const FirmwareRomSet& firmware,
                                      std::string& error) {
    if (!firmware.ready()) {
        clear();
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), error);
}

bool Swp00MapPageSelectorTables::load_normalized_subcpu(
    const std::vector<std::uint8_t>& sub_cpu, std::string& error) {
    clear();
    error.clear();
    if (sub_cpu.size() != kRomBytes)
        return fail(error, "Normalized QS300 SubCPU ROM must be exactly 512 KiB");

    if (!same_bytes(sub_cpu, 0x693CU, kClassLookupInstruction.data(),
                    kClassLookupInstruction.size()) ||
        !same_bytes(sub_cpu, 0x6954U, kSelectorAInstruction.data(),
                    kSelectorAInstruction.size()) ||
        !same_bytes(sub_cpu, 0x6972U, kSelectorBInstruction.data(),
                    kSelectorBInstruction.size()) ||
        !same_bytes(sub_cpu, 0x6984U, kSelectorBDefaultInstruction.data(),
                    kSelectorBDefaultInstruction.size()) ||
        !same_bytes(sub_cpu, 0x69B8U, kPageBaseCalculation.data(),
                    kPageBaseCalculation.size())) {
        return fail(error, "QS300 H8 map-page selector instruction sequence mismatch");
    }

    if (kSelectorTableBOffset + kTableBytes > sub_cpu.size())
        return fail(error, "QS300 map-page selector tables are outside SubCPU ROM");

    std::array<std::uint8_t, kTableBytes> class_table{};
    std::array<std::uint8_t, kTableBytes> selector_a{};
    std::array<std::uint8_t, kTableBytes> selector_b{};
    std::copy_n(sub_cpu.data() + kClassTableOffset, kTableBytes, class_table.begin());
    std::copy_n(sub_cpu.data() + kSelectorTableAOffset, kTableBytes, selector_a.begin());
    std::copy_n(sub_cpu.data() + kSelectorTableBOffset, kTableBytes, selector_b.begin());

    for (const auto value : class_table) {
        if (value >= 10U)
            return fail(error, "QS300 class-dispatch table value is outside 0..9");
    }

    std::uint8_t a_min = 0xFFU;
    std::uint8_t a_max = 0U;
    std::uint8_t b_min = 0xFFU;
    std::uint8_t b_max = 0U;
    for (const auto value : selector_a) {
        if (value >= kMapPageCount)
            return fail(error, "QS300 selector table A contains an invalid map-page value");
        a_min = std::min(a_min, value);
        a_max = std::max(a_max, value);
    }
    for (const auto value : selector_b) {
        if (value >= kMapPageCount)
            return fail(error, "QS300 selector table B contains an invalid map-page value");
        b_min = std::min(b_min, value);
        b_max = std::max(b_max, value);
    }

    m_class_table = class_table;
    m_selector_a = selector_a;
    m_selector_b = selector_b;
    m_summary.class_table_entries = class_table.size();
    m_summary.selector_a_entries = selector_a.size();
    m_summary.selector_b_entries = selector_b.size();
    m_summary.selector_a_min = a_min;
    m_summary.selector_a_max = a_max;
    m_summary.selector_b_min = b_min;
    m_summary.selector_b_max = b_max;
    m_ready = true;
    return true;
}

void Swp00MapPageSelectorTables::clear() noexcept {
    m_ready = false;
    m_summary = {};
    m_class_table = {};
    m_selector_a = {};
    m_selector_b = {};
}

bool Swp00MapPageSelectorTables::map_page_base(
    std::uint8_t selector, std::uint32_t& address) noexcept {
    if (static_cast<std::size_t>(selector) >= kMapPageCount)
        return false;
    address = kMapBase + static_cast<std::uint32_t>(selector) * kMapPageBytes;
    return true;
}

} // namespace qs300
