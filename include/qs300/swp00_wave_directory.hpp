#pragma once

#include "qs300/firmware_rom_set.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// One 16-byte entry from the QS300 SubCPU AWM2 Wave Number descriptor table.
// The first four bytes and byte 13 are retained raw because their meanings
// have not yet been proven. All multi-byte fields below are ROM big-endian.
struct Swp00WaveDescriptor {
    std::uint16_t wave_number{};
    std::uint16_t descriptor_index{};
    std::uint8_t key_low{};
    std::uint8_t key_high{}; // 0xFF terminal byte is normalized to MIDI 127.
    std::uint16_t samples_before_loop{};
    std::uint32_t loop_samples{}; // 24-bit ROM field, widened for host use.
    std::uint32_t loop_anchor_address{}; // 24-bit SWP00 Wave ROM address.
    std::uint8_t format_control{};
    bool terminal_key_marker{};
    std::array<std::uint8_t, 16> raw{};
};

struct Swp00WaveGroup {
    std::uint16_t wave_number{};
    std::uint16_t first_descriptor{};
    std::uint16_t descriptor_count{};
};

struct Swp00WaveDirectorySummary {
    std::size_t wave_group_count{};
    std::size_t descriptor_count{};
    std::size_t groups_with_full_key_coverage{};
    std::size_t terminal_key_markers{};
    std::size_t file_bytes{};
};

class Swp00WaveDirectory final {
public:
    static constexpr std::size_t kRomBytes = 0x80000;
    static constexpr std::size_t kDescriptorBase = 0x3F748;
    static constexpr std::size_t kPointerTableBase = 0x43E98;
    static constexpr std::size_t kDescriptorBytes = 0x10;
    static constexpr std::size_t kDescriptorCount = 1141;
    static constexpr std::size_t kWaveGroupCount = 246;
    static constexpr std::size_t kPointerCount = kWaveGroupCount + 1;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& sub_cpu,
                                std::string& error);

    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }
    const Swp00WaveDirectorySummary& summary() const noexcept { return m_summary; }
    const std::vector<Swp00WaveDescriptor>& descriptors() const noexcept {
        return m_descriptors;
    }
    const std::array<Swp00WaveGroup, kWaveGroupCount>& groups() const noexcept {
        return m_groups;
    }

    const Swp00WaveGroup* group(std::uint16_t wave_number) const noexcept;
    const Swp00WaveDescriptor* select(std::uint16_t wave_number,
                                      std::uint8_t midi_note) const noexcept;
    const Swp00WaveDescriptor* descriptor(std::uint16_t index) const noexcept;

private:
    bool m_ready{};
    Swp00WaveDirectorySummary m_summary{};
    std::array<Swp00WaveGroup, kWaveGroupCount> m_groups{};
    std::vector<Swp00WaveDescriptor> m_descriptors;
};

} // namespace qs300
