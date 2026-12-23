#include "qs300/swp00_wave_directory.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <utility>

namespace qs300 {
namespace {
std::uint16_t read_be16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(p[0]) << 8U) |
        static_cast<std::uint16_t>(p[1]));
}

std::uint32_t read_be24(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 16U) |
           (static_cast<std::uint32_t>(p[1]) << 8U) |
           static_cast<std::uint32_t>(p[2]);
}

bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}
} // namespace

bool Swp00WaveDirectory::load(const FirmwareRomSet& firmware,
                              std::string& error) {
    if (!firmware.ready()) {
        clear();
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), error);
}

bool Swp00WaveDirectory::load_normalized_subcpu(
    const std::vector<std::uint8_t>& sub_cpu, std::string& error) {
    clear();
    error.clear();

    if (sub_cpu.size() != kRomBytes) {
        return fail(error, "Normalized QS300 SubCPU ROM must be exactly 512 KiB");
    }

    constexpr std::size_t pointer_bytes = kPointerCount * 2U;
    constexpr std::size_t descriptor_bytes = kDescriptorCount * kDescriptorBytes;
    if (kPointerTableBase > sub_cpu.size() ||
        pointer_bytes > sub_cpu.size() - kPointerTableBase ||
        kDescriptorBase > sub_cpu.size() ||
        descriptor_bytes > sub_cpu.size() - kDescriptorBase) {
        return fail(error, "QS300 AWM2 Wave Number table is outside SubCPU ROM");
    }

    std::array<std::uint16_t, kPointerCount> pointers{};
    for (std::size_t i = 0; i < kPointerCount; ++i) {
        pointers[i] = read_be16(sub_cpu.data() + kPointerTableBase + i * 2U);
        if ((pointers[i] % kDescriptorBytes) != 0U ||
            pointers[i] > descriptor_bytes) {
            return fail(error, "Invalid AWM2 Wave Number descriptor pointer at entry " +
                               std::to_string(i));
        }
        if (i != 0U && pointers[i] < pointers[i - 1U]) {
            return fail(error, "AWM2 Wave Number pointer table is not monotonic");
        }
    }

    if (pointers.front() != 0U || pointers.back() != descriptor_bytes) {
        std::ostringstream message;
        message << "AWM2 Wave Number pointer table must span 0..0x"
                << std::hex << descriptor_bytes;
        return fail(error, message.str());
    }

    std::vector<Swp00WaveDescriptor> parsed;
    parsed.reserve(kDescriptorCount);
    Swp00WaveDirectorySummary summary{};
    summary.wave_group_count = kWaveGroupCount;
    summary.descriptor_count = kDescriptorCount;
    summary.file_bytes = sub_cpu.size();

    std::array<Swp00WaveGroup, kWaveGroupCount> groups{};
    for (std::size_t wave = 0; wave < kWaveGroupCount; ++wave) {
        const auto first = static_cast<std::size_t>(pointers[wave] / kDescriptorBytes);
        const auto end = static_cast<std::size_t>(pointers[wave + 1U] / kDescriptorBytes);
        if (first == end) {
            return fail(error, "Empty QS300 AWM2 Wave Number group " +
                               std::to_string(wave));
        }

        Swp00WaveGroup group;
        group.wave_number = static_cast<std::uint16_t>(wave);
        group.first_descriptor = static_cast<std::uint16_t>(first);
        group.descriptor_count = static_cast<std::uint16_t>(end - first);
        groups[wave] = group;

        std::uint16_t next_key = 0U;
        std::size_t terminal_count = 0U;
        for (std::size_t index = first; index < end; ++index) {
            const auto offset = kDescriptorBase + index * kDescriptorBytes;
            const auto* raw = sub_cpu.data() + offset;

            Swp00WaveDescriptor descriptor;
            descriptor.wave_number = static_cast<std::uint16_t>(wave);
            descriptor.descriptor_index = static_cast<std::uint16_t>(index);
            descriptor.samples_before_loop = read_be16(raw + 4U);
            descriptor.loop_samples = read_be24(raw + 6U);
            descriptor.loop_anchor_address = read_be24(raw + 9U);
            descriptor.format_control = raw[12U];
            descriptor.key_low = raw[14U];
            descriptor.terminal_key_marker = raw[15U] == 0xFFU;
            descriptor.key_high = descriptor.terminal_key_marker ? 127U : raw[15U];
            std::copy_n(raw, kDescriptorBytes, descriptor.raw.begin());

            if (descriptor.key_low > descriptor.key_high ||
                descriptor.key_high > 127U) {
                return fail(error, "Invalid AWM2 note range in descriptor " +
                                   std::to_string(index));
            }
            if (descriptor.key_low != next_key) {
                return fail(error, "AWM2 key ranges have a gap or overlap in Wave Number " +
                                   std::to_string(wave) + " at descriptor " +
                                   std::to_string(index));
            }
            next_key = static_cast<std::uint16_t>(descriptor.key_high + 1U);

            if (descriptor.terminal_key_marker) {
                ++terminal_count;
                if (index + 1U != end || descriptor.key_high != 127U) {
                    return fail(error, "0xFF key terminator must be the final descriptor " 
                                       "of its Wave Number group");
                }
                ++summary.terminal_key_markers;
            }
            parsed.push_back(std::move(descriptor));
        }

        if (next_key != 128U || terminal_count != 1U) {
            return fail(error, "Wave Number " + std::to_string(wave) +
                               " does not have one complete 0..127 key map and one terminal marker");
        }
        ++summary.groups_with_full_key_coverage;
    }

    if (parsed.size() != kDescriptorCount) {
        return fail(error, "Parsed AWM2 descriptor count does not match ROM table");
    }

    m_groups = groups;
    m_descriptors = std::move(parsed);
    m_summary = summary;
    m_ready = true;
    return true;
}

void Swp00WaveDirectory::clear() noexcept {
    m_ready = false;
    m_summary = {};
    m_groups = {};
    m_descriptors.clear();
}

const Swp00WaveGroup* Swp00WaveDirectory::group(
    std::uint16_t wave_number) const noexcept {
    if (!m_ready || static_cast<std::size_t>(wave_number) >= m_groups.size())
        return nullptr;
    return &m_groups[static_cast<std::size_t>(wave_number)];
}

const Swp00WaveDescriptor* Swp00WaveDirectory::select(
    std::uint16_t wave_number, std::uint8_t midi_note) const noexcept {
    const auto* selected_group = group(wave_number);
    if (!selected_group || midi_note > 127U)
        return nullptr;

    const auto first = static_cast<std::size_t>(selected_group->first_descriptor);
    const auto end = first + selected_group->descriptor_count;
    for (auto index = first; index < end; ++index) {
        const auto& candidate = m_descriptors[index];
        if (candidate.key_low <= midi_note && midi_note <= candidate.key_high)
            return &candidate;
    }
    return nullptr;
}

const Swp00WaveDescriptor* Swp00WaveDirectory::descriptor(
    std::uint16_t index) const noexcept {
    if (!m_ready || static_cast<std::size_t>(index) >= m_descriptors.size())
        return nullptr;
    return &m_descriptors[static_cast<std::size_t>(index)];
}

} // namespace qs300
