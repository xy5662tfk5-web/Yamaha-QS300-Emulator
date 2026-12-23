#pragma once

#include "qs300/firmware_rom_set.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

struct Swp00NoteSampleRecord {
    std::uint16_t index{};
    std::array<std::uint8_t, 30> raw{};
};

struct Swp00NoteRecordMapEntry {
    std::uint8_t page{};
    std::uint8_t key_index{};
    std::uint16_t relative_offset{};
    std::uint16_t record_index{};
};

struct Swp00NoteRecordMapSummary {
    std::size_t page_count{};
    std::size_t entries_per_page{};
    std::size_t active_entries{};
    std::size_t distinct_records_referenced{};
    std::size_t record_count{};
    std::size_t record_size_bytes{};
};

class Swp00NoteRecordMap final {
public:
    static constexpr std::size_t kRomBytes = 0x80000;
    static constexpr std::size_t kRecordBase = 0x3B6EA;
    static constexpr std::size_t kRecordSize = 30;
    static constexpr std::size_t kRecordCount = 353;
    static constexpr std::size_t kMapBase = 0x3E048;
    static constexpr std::size_t kMapEnd = 0x3F748;
    static constexpr std::size_t kPageBytes = 0x100;
    static constexpr std::size_t kPageCount = (kMapEnd - kMapBase) / kPageBytes;
    static constexpr std::size_t kEntriesPerPage = 128;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& sub_cpu,
                                std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_ready; }
    const Swp00NoteRecordMapSummary& summary() const noexcept { return m_summary; }
    const Swp00NoteSampleRecord* select(std::uint8_t map_page,
                                        std::uint8_t key_index) const noexcept;
    bool lookup(std::uint8_t map_page, std::uint8_t key_index,
                std::uint16_t& record_index) const noexcept;
    const std::array<Swp00NoteRecordMapEntry,
                     kPageCount * kEntriesPerPage>& entries() const noexcept {
        return m_entries;
    }
    const std::array<Swp00NoteSampleRecord, kRecordCount>& records() const noexcept {
        return m_records;
    }

private:
    bool m_ready{};
    Swp00NoteRecordMapSummary m_summary{};
    std::array<Swp00NoteRecordMapEntry, kPageCount * kEntriesPerPage> m_entries{};
    std::array<Swp00NoteSampleRecord, kRecordCount> m_records{};
};

} // namespace qs300
