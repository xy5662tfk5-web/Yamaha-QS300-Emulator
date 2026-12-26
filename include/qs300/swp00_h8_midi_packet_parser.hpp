#pragma once

#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_part_state_slot_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

struct Swp00H8MidiPacket {
    std::uint8_t status{};
    std::uint8_t data1{};
    std::uint8_t data2{};
    std::uint8_t routing_tag{};
    std::uint8_t midi_byte_count{};
    bool has_data2{};
    Swp00PartStateSlotSelection part_state_slot{};

    std::uint8_t channel() const noexcept {
        return static_cast<std::uint8_t>(status & 0x0FU);
    }
    std::uint8_t message_type() const noexcept {
        return static_cast<std::uint8_t>(status >> 4U);
    }
    bool is_note_on() const noexcept {
        return message_type() == 0x09U && has_data2 && data2 != 0U;
    }
    bool is_note_off() const noexcept {
        return message_type() == 0x08U ||
            (message_type() == 0x09U && has_data2 && data2 == 0U);
    }
};

// Parses the firmware's internal packet: ordinary channel-voice MIDI bytes
// followed by the extra H8 routing trailer. It is deliberately not a parser
// for arbitrary USB/MIDI streams: SysEx and system-common messages are rejected.
class Swp00H8MidiPacketParser final {
public:
    static constexpr std::size_t kRomBytes = 0x80000U;
    static constexpr std::size_t kMidiLengthTableOffset = 0x2F844U;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    // packet_bytes must contain exactly one complete H8 internal frame,
    // including its routing trailer. No running status is inferred.
    bool parse(const std::uint8_t* packet_bytes,
               std::size_t packet_size,
               Swp00H8MidiPacket& result,
               std::string& error) const noexcept;

private:
    bool m_ready{};
    std::array<std::uint8_t,8U> m_midi_lengths{};
    Swp00PartStateSlotMap m_slot_map{};
};

} // namespace qs300
