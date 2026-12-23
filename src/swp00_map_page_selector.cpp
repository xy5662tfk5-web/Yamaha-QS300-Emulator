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
constexpr std::array<std::uint8_t, 8> kSelectorEntrySequence{{
    0x5EU, 0x02U, 0xA3U, 0xECU, 0x0DU, 0x05U, 0x0CU, 0x5BU
}};
constexpr std::array<std::uint8_t, 10> kInputStructureSequence{{
    0x0CU, 0x8AU, 0x01U, 0x00U, 0x6BU, 0x26U, 0x00U, 0x61U, 0x15U, 0x58U
}};
constexpr std::array<std::uint8_t, 10> kCallerInputSequence{{
    0x0CU, 0xA0U, 0x6EU, 0x68U, 0x00U, 0x03U, 0x5CU, 0x00U, 0xF9U, 0x84U
}};
constexpr std::array<std::uint8_t, 14> kModeDispatchSequence{{
    0xABU, 0x00U, 0x47U, 0x8EU, 0xABU, 0x01U, 0x47U,
    0x9AU, 0xABU, 0x02U, 0x47U, 0x86U, 0x40U, 0xE2U
}};
constexpr std::array<std::uint8_t, 8> kModeOneFlag1Sequence{{
    0x6EU, 0x6BU, 0x00U, 0x01U, 0xABU, 0x7FU, 0x46U, 0x18U
}};
constexpr std::array<std::uint8_t, 6> kModeOneFlag2Sequence{{
    0x6EU, 0x6BU, 0x00U, 0x02U, 0x46U, 0x18U
}};
constexpr std::array<std::uint8_t, 8> kPageBaseStoreInstruction{{
    0x01U, 0x00U, 0x6BU, 0xA3U, 0x00U, 0x61U, 0x16U, 0x5CU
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
        !same_bytes(sub_cpu, 0x6916U, kSelectorEntrySequence.data(),
                    kSelectorEntrySequence.size()) ||
        !same_bytes(sub_cpu, 0x6E2AU, kInputStructureSequence.data(),
                    kInputStructureSequence.size()) ||
        !same_bytes(sub_cpu, 0x6F88U, kCallerInputSequence.data(),
                    kCallerInputSequence.size()) ||
        !same_bytes(sub_cpu, 0x69A4U, kModeDispatchSequence.data(),
                    kModeDispatchSequence.size()) ||
        !same_bytes(sub_cpu, 0x6946U, kModeOneFlag1Sequence.data(),
                    kModeOneFlag1Sequence.size()) ||
        !same_bytes(sub_cpu, 0x6966U, kModeOneFlag2Sequence.data(),
                    kModeOneFlag2Sequence.size()) ||
        !same_bytes(sub_cpu, 0x69B8U, kPageBaseCalculation.data(),
                    kPageBaseCalculation.size()) ||
        !same_bytes(sub_cpu, 0x69C8U, kPageBaseStoreInstruction.data(),
                    kPageBaseStoreInstruction.size())) {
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

    if (selector_b[kSelectorBDefaultIndex] != 20U ||
        sub_cpu[0x39B81U] != selector_b[kSelectorBDefaultIndex]) {
        return fail(error, "QS300 alternate-mode default selector byte is not page 20");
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

bool Swp00MapPageSelectorTables::resolve(
    const Swp00MapPageSelectorContext& context,
    Swp00MapPageSelection& selection) const noexcept {
    if (!m_ready)
        return false;

    std::uint8_t selector = 0xFFU;
    Swp00MapPageSelectorSource source = Swp00MapPageSelectorSource::PrimaryTable;

    // H8 mode dispatch at 0x69A4: only mode 1 takes the alternate A/B/default path.
    if (context.global_mode == kAlternateSelectorMode) {
        if (context.state_flag_1 == 0x7FU) {
            selector = selector_a(context.lookup_index);
            source = Swp00MapPageSelectorSource::SelectorTableA;
        } else if (context.state_flag_2 == 0U) {
            selector = selector_b(context.lookup_index);
            source = Swp00MapPageSelectorSource::SelectorTableB;
        } else {
            selector = selector_b(kSelectorBDefaultIndex);
            source = Swp00MapPageSelectorSource::SelectorTableBDefault;
        }
    } else {
        selector = primary_selector(context.lookup_index);
        source = Swp00MapPageSelectorSource::PrimaryTable;
    }

    std::uint32_t page_base = 0;
    if (!map_page_base(selector, page_base))
        return false;

    selection.selector = selector;
    selection.page_base = page_base;
    selection.source = source;
    return true;
}

std::uint32_t Swp00MapPageSelectorTables::part_state_address(
    std::uint8_t state_index) noexcept {
    return kPartStateBase +
           static_cast<std::uint32_t>(state_index) * kPartStateStride;
}

bool Swp00MapPageSelectorTables::map_page_base(
    std::uint8_t selector, std::uint32_t& address) noexcept {
    if (static_cast<std::size_t>(selector) >= kMapPageCount)
        return false;
    address = kMapBase + static_cast<std::uint32_t>(selector) * kMapPageBytes;
    return true;
}

} // namespace qs300
