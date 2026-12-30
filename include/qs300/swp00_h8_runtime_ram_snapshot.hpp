#pragma once

#include "qs300/swp00_h8_aeg_release.hpp"
#include "qs300/swp00_h8_midi_packet_parser.hpp"
#include "qs300/swp00_h8_note_effect_pipeline.hpp"
#include "qs300/swp00_h8_per_key_effect_record_resolver.hpp"
#include "qs300/swp00_h8_part_note_page_resolver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

struct Swp00H8NoteEventContext {
    Swp00H8MidiPacket packet{};
    Swp00H8PartStateSnapshot part_state{};
    Swp00H8NoteEffectPipelineInput pipeline_input{};
    Swp00H8PerKeyEffectRecordMemorySnapshot per_key_effect_memory{};
    bool per_key_effect_memory_available{};
    std::array<Swp00H8AegReleaseContext,4U> aeg_release_contexts{};
    bool aeg_release_context_capture_available{};
};

// Bounded copy of an explicitly addressed H8 RAM image. It never fabricates
// startup defaults and never maps ROM bytes into RAM. Callers provide the
// actual captured address-space bytes and their 24-bit base address.
class Swp00H8RuntimeRamSnapshot final {
public:
    bool capture(const std::uint8_t* bytes,
                 std::size_t size,
                 std::uint32_t base_address,
                 std::string& error);

    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }
    std::uint32_t base_address() const noexcept { return m_base_address; }
    std::size_t size() const noexcept { return m_bytes.size(); }

    bool read_u8(std::uint32_t address,std::uint8_t& value) const noexcept;
    bool copy_part_state(Swp00H8PartStateSnapshot& result,
                         std::string& error) const noexcept;
    bool build_note_event_context(
        const Swp00H8MidiPacket& packet,
        std::uint32_t er3_base_address,
        Swp00H8NoteEventContext& result,
        std::string& error) const noexcept;

private:
    bool contains(std::uint32_t address,std::size_t length) const noexcept;

    bool m_ready{};
    std::uint32_t m_base_address{};
    std::vector<std::uint8_t> m_bytes;
};

} // namespace qs300
