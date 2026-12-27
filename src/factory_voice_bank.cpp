#include "qs300/factory_voice_bank.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <utility>

namespace qs300 {
namespace {
constexpr std::size_t kMainCpuBytes = 0x200000U;
constexpr std::size_t kSubCpuBytes = 0x080000U;
constexpr std::size_t kMainCpuSecondChipOffset = 0x100000U;
constexpr std::size_t kMainNameTableInChip = 0x02CF82U;
// main_cpu is the assembled 2 MiB region: ic04 first, ic24 second.
constexpr std::size_t kMainNameTable = kMainCpuSecondChipOffset + kMainNameTableInChip;
constexpr std::size_t kSubVoiceTable = 0x064094U;
constexpr std::size_t kCommonBytes = 0x3DU;
constexpr std::size_t kElementBytes = 0x50U;
constexpr std::size_t kVoiceCount = 128U;
constexpr std::size_t kExpectedTableEnd = 0x06E2D4U;

std::string rom_name(const std::uint8_t* data, std::size_t length) {
    while (length > 0U && (data[length - 1U] == 0U || data[length - 1U] == 0x20U))
        --length;
    return std::string(reinterpret_cast<const char*>(data), length);
}

std::uint16_t decode_14bit(const std::uint8_t high,
                           const std::uint8_t low) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(high & 0x7FU) << 7U) |
        static_cast<std::uint16_t>(low & 0x7FU));
}

bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}
} // namespace

bool FactoryVoiceBank::load(const FirmwareRomSet& firmware, std::string& error) {
    if (!firmware.ready()) {
        clear();
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_regions(firmware.main_cpu_rom(),
                                   firmware.sub_cpu_rom(), error);
}

bool FactoryVoiceBank::load_normalized_regions(
    const std::vector<std::uint8_t>& main_cpu,
    const std::vector<std::uint8_t>& sub_cpu,
    std::string& error) {
    clear();
    error.clear();
    if (main_cpu.size() != kMainCpuBytes)
        return fail(error, "Normalized QS300 Main CPU region must be 2 MiB");
    if (sub_cpu.size() != kSubCpuBytes)
        return fail(error, "Normalized QS300 SubCPU ROM must be 512 KiB");
    if (kMainNameTable + kVoiceCount * 12U > main_cpu.size())
        return fail(error, "Main CPU factory voice name table is outside ROM");
    if (kSubVoiceTable >= sub_cpu.size())
        return fail(error, "SubCPU factory voice table is outside ROM");

    std::vector<FactoryNormalVoice> parsed;
    parsed.reserve(kVoiceCount);
    FactoryVoiceBankSummary summary{};
    std::size_t cursor = kSubVoiceTable;

    for (std::size_t index = 0; index < kVoiceCount; ++index) {
        if (cursor > sub_cpu.size() || kCommonBytes > sub_cpu.size() - cursor)
            return fail(error, "Truncated factory Voice Common block at slot " +
                               std::to_string(index + 1U));

        const auto* common = sub_cpu.data() + cursor;
        FactoryNormalVoice voice;
        voice.slot = static_cast<std::uint8_t>(index + 1U);
        voice.rom_offset = cursor;
        std::copy_n(common, kCommonBytes, voice.common_raw.begin());
        voice.name = rom_name(common, 10U);
        voice.category = common[0x0AU];
        voice.element_switch_mask = common[0x0BU];
        voice.voice_level = common[0x0CU];
        voice.velocity_sensitivity_depth = common[0x0DU];
        voice.velocity_sensitivity_offset = common[0x0EU];
        voice.reverb_send = common[0x0FU];
        voice.chorus_send = common[0x10U];
        voice.chorus_to_reverb = common[0x11U];
        voice.variation_type_msb = common[0x12U];
        voice.variation_type_lsb = common[0x13U];
        voice.play_mode = common[0x20U];

        if ((voice.element_switch_mask & 0xF0U) != 0U)
            return fail(error, "Invalid Element Switch mask at factory Voice slot " +
                               std::to_string(index + 1U));

        const auto* main_name = main_cpu.data() + kMainNameTable + index * 12U;
        voice.main_cpu_name = rom_name(main_name, 10U);
        voice.name_matches_main_cpu = voice.name == voice.main_cpu_name;
        const auto main_category = main_cpu[kMainNameTable + index * 12U + 11U];
        if (main_category != voice.category) {
            std::ostringstream message;
            message << "Main/SubCPU factory Voice category mismatch at slot "
                    << (index + 1U) << " (Main CPU 0x" << std::hex
                    << static_cast<unsigned>(main_category) << ", SubCPU 0x"
                    << static_cast<unsigned>(voice.category) << ")";
            return fail(error, message.str());
        }

        const auto element_count = static_cast<std::size_t>(
            (voice.element_switch_mask & 0x01U) +
            ((voice.element_switch_mask >> 1U) & 0x01U) +
            ((voice.element_switch_mask >> 2U) & 0x01U) +
            ((voice.element_switch_mask >> 3U) & 0x01U));
        const auto record_length = kCommonBytes + element_count * kElementBytes + 1U;
        if (record_length > sub_cpu.size() - cursor)
            return fail(error, "Truncated factory Voice Element data at slot " +
                               std::to_string(index + 1U));

        voice.elements.reserve(element_count);
        auto element_cursor = cursor + kCommonBytes;
        for (std::size_t element_index = 0; element_index < 4U; ++element_index) {
            if ((voice.element_switch_mask & (1U << element_index)) == 0U)
                continue;

            const auto* raw = sub_cpu.data() + element_cursor;
            FactoryVoiceElement element;
            element.number = static_cast<std::uint8_t>(element_index + 1U);
            element.wave_number = decode_14bit(raw[0x00U], raw[0x01U]);
            element.note_low = raw[0x02U];
            element.note_high = raw[0x03U];
            element.velocity_low = raw[0x04U];
            element.velocity_high = raw[0x05U];
            element.filter_curve = raw[0x06U];
            element.lfo_wave = raw[0x07U];
            element.lfo_phase_init = raw[0x08U];
            element.lfo_speed = raw[0x09U];
            element.plfo_delay = raw[0x0AU];
            element.plfo_fade_time = raw[0x0BU];
            element.lfo_pmd = raw[0x0CU];
            element.lfo_fmd = raw[0x0DU];
            element.lfo_amd = raw[0x0EU];
            element.note_shift = static_cast<std::int16_t>(raw[0x0FU]) - 0x40;
            element.detune_cents = static_cast<std::int16_t>(raw[0x10U]) - 0x40;
            element.pitch_scaling_rate = raw[0x11U];
            element.pitch_scaling_center = raw[0x12U];
            element.pitch_eg_depth = raw[0x13U];
            element.peg_depth_velocity_level_sensitivity =
                static_cast<std::int16_t>(raw[0x14U]) - 0x40;
            element.peg_depth_velocity_rate_sensitivity =
                static_cast<std::int16_t>(raw[0x15U]) - 0x40;
            element.peg_depth_rate_scaling =
                static_cast<std::int16_t>(raw[0x16U]) - 0x40;
            element.peg_rate_scaling_center = raw[0x17U];
            std::copy_n(raw + 0x18U, element.peg_rates.size(), element.peg_rates.begin());
            std::copy_n(raw + 0x1CU, element.peg_levels.size(), element.peg_levels.begin());
            element.filter_resonance = raw[0x21U];
            element.filter_velocity_sensitivity = raw[0x22U];
            element.filter_cutoff = raw[0x23U];
            std::copy_n(raw + 0x24U, element.filter_scaling_breakpoints.size(),
                        element.filter_scaling_breakpoints.begin());
            for (std::size_t i = 0; i < element.filter_scaling_offsets.size(); ++i)
                element.filter_scaling_offsets[i] =
                    static_cast<std::int16_t>(raw[0x28U + i]) - 0x3F;
            element.feg_velocity_level_sensitivity =
                static_cast<std::int16_t>(raw[0x2CU]) - 0x40;
            element.feg_velocity_rate_sensitivity =
                static_cast<std::int16_t>(raw[0x2DU]) - 0x40;
            element.feg_rate_scaling =
                static_cast<std::int16_t>(raw[0x2EU]) - 0x40;
            element.feg_rate_scaling_center = raw[0x2FU];
            std::copy_n(raw + 0x30U, element.feg_rates.size(), element.feg_rates.begin());
            std::copy_n(raw + 0x34U, element.feg_levels.size(), element.feg_levels.begin());
            element.element_level = raw[0x39U];
            std::copy_n(raw + 0x3AU, element.level_scaling_breakpoints.size(),
                        element.level_scaling_breakpoints.begin());
            for (std::size_t i = 0; i < element.level_scaling_offsets.size(); ++i)
                element.level_scaling_offsets[i] =
                    static_cast<std::int16_t>(raw[0x3EU + i]) - 0x3F;
            element.velocity_curve = raw[0x42U];
            element.pan = raw[0x43U];
            element.aeg_rate_scaling =
                static_cast<std::int16_t>(raw[0x44U]) - 0x40;
            element.aeg_rate_scaling_center = raw[0x45U];
            element.aeg_key_on_delay = raw[0x46U];
            element.aeg_attack_rate = raw[0x47U];
            element.aeg_decay1_rate = raw[0x48U];
            element.aeg_decay2_rate = raw[0x49U];
            element.aeg_release_rate = raw[0x4AU];
            element.aeg_decay1_level = raw[0x4BU];
            element.aeg_decay2_level = raw[0x4CU];
            element.address_offset = decode_14bit(raw[0x4DU], raw[0x4EU]);
            element.resonance_sensitivity =
                static_cast<std::int16_t>(raw[0x4FU]) - 0x40;
            std::copy_n(raw, kElementBytes, element.raw.begin());

            if (element.pitch_scaling_rate > 5U ||
                element.pitch_scaling_center > 127U)
                return fail(error, "Invalid Pitch Scaling Rate/Center Note in factory Voice slot " +
                                   std::to_string(index + 1U));

            if (element.note_low > element.note_high ||
                element.note_high > 127U ||
                element.velocity_low > element.velocity_high ||
                element.velocity_high > 127U)
                return fail(error, "Invalid key/velocity limit in factory Voice slot " +
                                   std::to_string(index + 1U));

            voice.elements.push_back(std::move(element));
            element_cursor += kElementBytes;
        }

        const auto terminator_offset = cursor + record_length - 1U;
        if (sub_cpu[terminator_offset] != 0U)
            return fail(error, "Missing zero terminator in factory Voice slot " +
                               std::to_string(index + 1U));

        voice.record_length = record_length;
        summary.active_elements += voice.elements.size();
        summary.name_matches += voice.name_matches_main_cpu ? 1U : 0U;
        ++summary.category_matches;
        parsed.push_back(std::move(voice));
        cursor += record_length;
    }

    if (cursor != kExpectedTableEnd) {
        std::ostringstream message;
        message << "Factory Voice table ended at 0x" << std::hex << cursor
                << " instead of expected 0x" << kExpectedTableEnd;
        return fail(error, message.str());
    }

    summary.voices = parsed.size();
    summary.table_end_offset = cursor;
    m_voices = std::move(parsed);
    m_summary = summary;
    m_ready = true;
    return true;
}

void FactoryVoiceBank::clear() noexcept {
    m_ready = false;
    m_summary = {};
    m_voices.clear();
}

const FactoryNormalVoice* FactoryVoiceBank::voice(std::uint8_t slot) const noexcept {
    if (!m_ready || slot == 0U || static_cast<std::size_t>(slot) > m_voices.size())
        return nullptr;
    return &m_voices[static_cast<std::size_t>(slot) - 1U];
}

} // namespace qs300
