#include "qs300/swp00_note_record_map.hpp"

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void put_be16(std::vector<std::uint8_t>& bytes, std::size_t offset,
              std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value >> 8U);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value & 0xFFU);
}
}

int main() {
    std::vector<std::uint8_t> rom(qs300::Swp00NoteRecordMap::kRomBytes, 0U);

    // Populate the full 23-page map; all 353 pool records are referenced.
    for (std::size_t page = 0; page < qs300::Swp00NoteRecordMap::kPageCount; ++page) {
        for (std::size_t key = 0; key < qs300::Swp00NoteRecordMap::kEntriesPerPage; ++key) {
            const auto record = static_cast<std::uint16_t>(
                (page * qs300::Swp00NoteRecordMap::kEntriesPerPage + key) %
                qs300::Swp00NoteRecordMap::kRecordCount);
            const auto offset = static_cast<std::uint16_t>(
                record * qs300::Swp00NoteRecordMap::kRecordSize);
            put_be16(rom, qs300::Swp00NoteRecordMap::kMapBase +
                          page * qs300::Swp00NoteRecordMap::kPageBytes + key * 2U,
                     offset);
        }
    }
    // Test an empty key slot: 0xFFFF means no record.
    put_be16(rom, qs300::Swp00NoteRecordMap::kMapBase + 1U * 2U, 0xFFFFU);

    // Raw 30-byte record payload is kept unchanged.
    auto* raw = rom.data() + qs300::Swp00NoteRecordMap::kRecordBase;
    raw[0] = 0x3CU;
    raw[1] = 0x22U;
    raw[19] = 0x12U;
    raw[28] = 0x80U;
    raw[29] = 0xFCU;

    qs300::Swp00NoteRecordMap map;
    std::string error;
    if (!map.load_normalized_subcpu(rom, error) || !map.ready())
        return EXIT_FAILURE;

    const auto& summary = map.summary();
    if (summary.page_count != 23U || summary.entries_per_page != 128U ||
        summary.active_entries != 2943U ||
        summary.distinct_records_referenced != 353U ||
        summary.record_count != 353U || summary.record_size_bytes != 30U)
        return EXIT_FAILURE;

    const auto* record = map.select(0U, 0U);
    if (!record || record->index != 0U ||
        record->raw[0] != 0x3CU || record->raw[1] != 0x22U ||
        record->raw[19] != 0x12U || record->raw[28] != 0x80U ||
        record->raw[29] != 0xFCU)
        return EXIT_FAILURE;

    std::uint16_t index = 0;
    if (map.lookup(0U, 1U, index) || map.select(0U, 1U) != nullptr)
        return EXIT_FAILURE;
    if (!map.lookup(22U, 127U, index) || index >= 353U)
        return EXIT_FAILURE;
    if (map.select(23U, 0U) != nullptr ||
        map.select(0U, 128U) != nullptr ||
        map.lookup(0U, 128U, index))
        return EXIT_FAILURE;

    auto malformed = rom;
    put_be16(malformed, qs300::Swp00NoteRecordMap::kMapBase, 1U);
    qs300::Swp00NoteRecordMap rejected;
    if (rejected.load_normalized_subcpu(malformed, error) || rejected.ready())
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
