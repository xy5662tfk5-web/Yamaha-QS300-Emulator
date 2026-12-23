#include "qs300/swp00_wave_directory.hpp"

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
void put_be24(std::vector<std::uint8_t>& bytes, std::size_t offset,
              std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>((value >> 16U) & 0xFFU);
    bytes[offset + 1U] = static_cast<std::uint8_t>((value >> 8U) & 0xFFU);
    bytes[offset + 2U] = static_cast<std::uint8_t>(value & 0xFFU);
}
}

int main() {
    std::vector<std::uint8_t> rom(qs300::Swp00WaveDirectory::kRomBytes, 0U);

    // The real table has 246 non-empty Wave Number groups and 1,141
    // descriptors. This deterministic fixture uses one full-range descriptor
    // per group while keeping the production table geometry.
    std::size_t descriptor_index = 0U;
    for (std::size_t wave = 0; wave < qs300::Swp00WaveDirectory::kWaveGroupCount; ++wave) {
        const auto pointer = static_cast<std::uint16_t>(
            descriptor_index * qs300::Swp00WaveDirectory::kDescriptorBytes);
        put_be16(rom, qs300::Swp00WaveDirectory::kPointerTableBase + wave * 2U, pointer);

        const auto offset = qs300::Swp00WaveDirectory::kDescriptorBase +
                            descriptor_index * qs300::Swp00WaveDirectory::kDescriptorBytes;
        rom[offset + 0U] = 0x00U;
        rom[offset + 1U] = static_cast<std::uint8_t>(wave);
        rom[offset + 4U] = 0x00U;
        rom[offset + 5U] = 0x20U;
        put_be24(rom, offset + 6U, 0x001234U);
        put_be24(rom, offset + 9U, 0x012345U);
        rom[offset + 12U] = 0x80U;
        rom[offset + 14U] = 0U;
        rom[offset + 15U] = 0xFFU;
        ++descriptor_index;
    }
    put_be16(rom, qs300::Swp00WaveDirectory::kPointerTableBase +
                   qs300::Swp00WaveDirectory::kWaveGroupCount * 2U,
             static_cast<std::uint16_t>(
                 descriptor_index * qs300::Swp00WaveDirectory::kDescriptorBytes));

    qs300::Swp00WaveDirectory directory;
    std::string error;
    if (!directory.load_normalized_subcpu(rom, error) || !directory.ready())
        return EXIT_FAILURE;

    const auto& summary = directory.summary();
    if (summary.wave_group_count != 246U ||
        summary.descriptor_count != 246U ||
        summary.groups_with_full_key_coverage != 246U ||
        summary.terminal_key_markers != 246U)
        return EXIT_FAILURE;

    const auto* group = directory.group(215U);
    const auto* selected = directory.select(215U, 60U);
    if (!group || group->first_descriptor != 215U ||
        group->descriptor_count != 1U || !selected ||
        selected->wave_number != 215U ||
        selected->descriptor_index != 215U ||
        selected->key_low != 0U || selected->key_high != 127U ||
        !selected->terminal_key_marker ||
        selected->samples_before_loop != 32U ||
        selected->loop_samples != 0x1234U ||
        selected->loop_anchor_address != 0x12345U ||
        selected->format_control != 0x80U)
        return EXIT_FAILURE;

    if (directory.select(246U, 60U) != nullptr ||
        directory.select(215U, 128U) != nullptr ||
        directory.descriptor(246U) != nullptr)
        return EXIT_FAILURE;

    auto malformed = rom;
    malformed[qs300::Swp00WaveDirectory::kPointerTableBase + 2U] = 0x00U;
    malformed[qs300::Swp00WaveDirectory::kPointerTableBase + 3U] = 0x00U;
    qs300::Swp00WaveDirectory rejected;
    if (rejected.load_normalized_subcpu(malformed, error) || rejected.ready())
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
