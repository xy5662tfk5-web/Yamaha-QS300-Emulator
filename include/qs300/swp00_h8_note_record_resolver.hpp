#pragma once

#include "qs300/swp00_note_record_map.hpp"

#include <cstdint>
#include <string>

namespace qs300 {

// Machine-level inputs to H8 note resolver 0x06468. The key is the normalized
// value already written to 0x611564; velocity is the value in 0x611565 before
// the resolver applies per-part depth and offset.
struct Swp00H8NoteRecordInput {
    std::uint8_t map_page_selector_code{};   // PartState + 0xC6
    std::uint8_t normalized_midi_key{};       // RAM 0x611564
    std::uint8_t velocity{};                 // RAM 0x611565
    std::uint8_t velocity_sensitivity_depth{}; // PartState + 0x0C
    std::uint8_t velocity_sensitivity_offset{};// PartState + 0x0D
    std::uint8_t alternate_key{};             // RAM 0x611562 (used for B6 branch)
    std::uint8_t global_mode{};               // RAM 0x60FDC0
    std::uint8_t part_flag_7{};               // PartState + 0x07
    std::uint32_t per_key_record_table{};      // PartState + 0xC2 pointer
};

enum class Swp00H8RecordPointerKind : std::uint8_t {
    PrimaryNoteMapRecord,
    FixedRecordAt2198,
    PerKeyRecordTable
};

struct Swp00H8NoteRecordResult {
    std::uint8_t adjusted_velocity{};
    std::uint8_t map_page{};
    std::uint16_t record_index{};
    std::uint16_t relative_offset{};
    std::uint32_t primary_record_address{};
    std::uint32_t secondary_record_address{};
    std::uint32_t effect_send_record_address{};
    // Send bytes from the primary ROM record. They are the active effect-send
    // inputs only when effect_send_source_is_primary_record is true.
    std::uint8_t record_reverb_send{};
    std::uint8_t record_chorus_send{};
    std::uint8_t record_variation_send{};
    Swp00H8RecordPointerKind secondary_pointer_kind{
        Swp00H8RecordPointerKind::PrimaryNoteMapRecord};
    bool primary_record_found{};
    bool alternate_key_in_fixed_range{};
    bool effect_send_uses_primary_record{};
    bool effect_send_source_is_primary_record{};
    bool selected_record_has_extended_metadata{};
    std::uint8_t selected_record_metadata_index{};
    std::string error;
};

// Reproduces the primary 0x06468 lookup and the following 0x064F2..0x06588
// choice of 0x6115B6. It deliberately does not infer PartState+0xC6 or
// PartState+0xC2 from a Factory Voice: those values are caller-owned state.
class Swp00H8NoteRecordResolver final {
public:
    bool resolve(const Swp00NoteRecordMap& map,
                 const Swp00H8NoteRecordInput& input,
                 Swp00H8NoteRecordResult& result) const;

    static std::uint8_t adjust_velocity(std::uint8_t velocity,
                                        std::uint8_t sensitivity_depth,
                                        std::uint8_t sensitivity_offset) noexcept;
};

} // namespace qs300
