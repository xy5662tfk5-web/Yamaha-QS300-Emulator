#include "qs300/swp00_note_record_map.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace qs300 {
namespace {
std::uint16_t read_be16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(p[0]) << 8U) |
        static_cast<std::uint16_t>(p[1]));
}
bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}
} // namespace

bool Swp00NoteRecordMap::load(const FirmwareRomSet& firmware,
                              std::string& error) {
    if (!firmware.ready()) {
        clear();
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), error);
}

bool Swp00NoteRecordMap::load_normalized_subcpu(
    const std::vector<std::uint8_t>& sub_cpu, std::string& error) {
    clear();
    error.clear();

    if (sub_cpu.size() != kRomBytes)
        return fail(error, "Normalized QS300 SubCPU ROM must be exactly 512 KiB");
    if (kRecordBase + kRecordCount * kRecordSize != kMapBase)
        return fail(error, "QS300 30-byte record pool geometry is inconsistent");
    if (kMapBase + kPageCount * kPageBytes != kMapEnd)
        return fail(error, "QS300 note lookup map geometry is inconsistent");
    if (kMapEnd > sub_cpu.size() ||
        kRecordBase + kRecordCount * kRecordSize > sub_cpu.size())
        return fail(error, "QS300 note lookup regions are outside SubCPU ROM");

    std::array<Swp00NoteRecordMapEntry, kPageCount * kEntriesPerPage> entries{};
    std::array<Swp00NoteSampleRecord, kRecordCount> records{};
    std::array<bool, kRecordCount> referenced{};
    Swp00NoteRecordMapSummary summary{};
    summary.page_count = kPageCount;
    summary.entries_per_page = kEntriesPerPage;
    summary.record_count = kRecordCount;
    summary.record_size_bytes = kRecordSize;

    for (std::size_t i = 0; i < kRecordCount; ++i) {
        auto& record = records[i];
        record.index = static_cast<std::uint16_t>(i);
        const auto offset = kRecordBase + i * kRecordSize;
        std::copy_n(sub_cpu.data() + offset, kRecordSize, record.raw.begin());
    }

    for (std::size_t page = 0; page < kPageCount; ++page) {
        const auto page_base = kMapBase + page * kPageBytes;
        for (std::size_t key = 0; key < kEntriesPerPage; ++key) {
            const auto slot = page * kEntriesPerPage + key;
            auto& entry = entries[slot];
            entry.page = static_cast<std::uint8_t>(page);
            entry.key_index = static_cast<std::uint8_t>(key);

            const auto relative = read_be16(sub_cpu.data() + page_base + key * 2U);
            entry.relative_offset = relative;
            if (relative == 0xFFFFU)
                continue;
            if ((relative % kRecordSize) != 0U)
                return fail(error, "Note map contains a non-30-byte-aligned record offset");
            if (static_cast<std::size_t>(relative) >= kRecordCount * kRecordSize)
                return fail(error, "Note map points outside the 353-record pool");

            const auto record_index = static_cast<std::size_t>(relative / kRecordSize);
            entry.record_index = static_cast<std::uint16_t>(record_index);
            referenced[record_index] = true;
            ++summary.active_entries;
        }
    }

    summary.distinct_records_referenced = static_cast<std::size_t>(
        std::count(referenced.begin(), referenced.end(), true));
    if (summary.distinct_records_referenced != kRecordCount)
        return fail(error, "QS300 note maps do not reference all 353 sample records");

    m_entries = std::move(entries);
    m_records = std::move(records);
    m_summary = summary;
    m_ready = true;
    return true;
}

void Swp00NoteRecordMap::clear() noexcept {
    m_ready = false;
    m_summary = {};
    m_entries = {};
    m_records = {};
}

bool Swp00NoteRecordMap::lookup(std::uint8_t map_page,
                                std::uint8_t key_index,
                                std::uint16_t& record_index) const noexcept {
    if (!m_ready || static_cast<std::size_t>(map_page) >= kPageCount ||
        static_cast<std::size_t>(key_index) >= kEntriesPerPage)
        return false;
    const auto slot = static_cast<std::size_t>(map_page) * kEntriesPerPage +
                      static_cast<std::size_t>(key_index);
    const auto& entry = m_entries[slot];
    if (entry.relative_offset == 0xFFFFU)
        return false;
    record_index = entry.record_index;
    return true;
}

const Swp00NoteSampleRecord* Swp00NoteRecordMap::select(
    std::uint8_t map_page, std::uint8_t key_index) const noexcept {
    std::uint16_t index = 0;
    if (!lookup(map_page, key_index, index))
        return nullptr;
    return &m_records[static_cast<std::size_t>(index)];
}

} // namespace qs300
