#include "qs300/factory_voice_bank.hpp"
#include "qs300/factory_voice_playback_resolver.hpp"
#include "qs300/swp00_wave_directory.hpp"
#include "qs300/reference_voice_bank.hpp"

#include <cstdint>
#include <cstdlib>
#include <array>
#include <string>
#include <vector>

namespace {
constexpr std::size_t kMainCpuSecondChipOffset = 0x100000U;
constexpr std::size_t kMainNameTableInChip = 0x02CF82U;
constexpr std::size_t kMainNameTable = kMainCpuSecondChipOffset + kMainNameTableInChip;
constexpr std::size_t kSubVoiceTable = 0x064094U;

void set_name(std::uint8_t* target, const std::string& name) {
    for (std::size_t i = 0; i < name.size() && i < 10U; ++i)
        target[i] = static_cast<std::uint8_t>(name[i]);
}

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
    // Match FirmwareRomSet: the assembled Main CPU region is ic04 at
    // 0x000000 followed by ic24 at 0x100000. The name table offset 0x2CF82
    // is relative to ic24, not to the beginning of the assembled region.
    std::vector<std::uint8_t> main_cpu(0x200000U, 0U);
    std::vector<std::uint8_t> sub_cpu(0x080000U, 0U);

    // Reproduce the audited factory element-count distribution so that the
    // synthetic table has the same final boundary as the actual QS300 ROM.
    std::vector<unsigned> counts;
    counts.push_back(3U); // CrystaLake: three enabled Elements
    counts.push_back(1U);
    counts.push_back(1U);
    for (unsigned i = 0; i < 23U; ++i) counts.push_back(2U);
    for (unsigned i = 0; i < 39U; ++i) counts.push_back(3U);
    for (unsigned i = 0; i < 63U; ++i) counts.push_back(4U);
    if (counts.size() != 128U) return EXIT_FAILURE;

    std::size_t cursor = kSubVoiceTable;
    for (std::size_t i = 0; i < counts.size(); ++i) {
        auto* common = sub_cpu.data() + cursor;
        const std::string name = (i == 0U) ? "CrystaLake" : "Voice";
        set_name(common, name);
        common[0x0AU] = (i == 0U) ? 0x0CU : 0x00U;
        common[0x0BU] = static_cast<std::uint8_t>((1U << counts[i]) - 1U);
        if (i == 0U) {
            common[0x0CU] = 91U;
            common[0x0DU] = 80U;
            common[0x0EU] = 48U;
            common[0x0FU] = 73U;
            common[0x10U] = 48U;
            common[0x11U] = 96U;
            common[0x12U] = 6U;
            common[0x14U] = 0x12U;
            common[0x15U] = 0x34U;
            common[0x16U] = 0x56U;
            common[0x17U] = 0x78U;
            common[0x18U] = 0x23U;
            common[0x19U] = 0x45U;
            common[0x1AU] = 0x34U;
            common[0x1BU] = 0x56U;
            common[0x1CU] = 0x45U;
            common[0x1DU] = 0x67U;
            common[0x1FU] = 0x5AU;
            common[0x13U] = 0U;
            common[0x20U] = 1U;
        }
        cursor += 0x3DU;

        for (unsigned e = 0; e < counts[i]; ++e) {
            auto* element = sub_cpu.data() + cursor;
            const unsigned wave = (i == 0U && e == 0U) ? 215U :
                                  (i == 0U ? 227U : 37U);
            element[0x00U] = static_cast<std::uint8_t>((wave >> 7U) & 0x7FU);
            element[0x01U] = static_cast<std::uint8_t>(wave & 0x7FU);
            element[0x02U] = 0U;
            element[0x03U] = 127U;
            element[0x04U] = 1U;
            element[0x05U] = 127U;
            if (i == 0U && e == 0U) {
                element[0x06U] = 1U;
                element[0x07U] = 2U;
                element[0x08U] = 1U;
                element[0x09U] = 63U;
                element[0x0AU] = 10U;
                element[0x0BU] = 11U;
                element[0x0CU] = 12U;
                element[0x0DU] = 13U;
                element[0x0EU] = 14U;
                element[0x13U] = 2U;
                element[0x14U] = 0x47U;
                element[0x15U] = 0x39U;
                element[0x16U] = 0x41U;
                element[0x17U] = 64U;
                for (unsigned n = 0; n < 4U; ++n) {
                    element[0x18U + n] = static_cast<std::uint8_t>(n + 1U);
                    element[0x24U + n] = static_cast<std::uint8_t>(n + 1U);
                    element[0x30U + n] = static_cast<std::uint8_t>(n + 5U);
                    element[0x3AU + n] = static_cast<std::uint8_t>(n + 4U);
                }
                for (unsigned n = 0; n < 5U; ++n) {
                    element[0x1CU + n] = static_cast<std::uint8_t>((n + 1U) * 10U);
                    element[0x34U + n] = static_cast<std::uint8_t>((n + 1U) * 11U);
                }
                const std::uint8_t filter_offsets[4]{0x01U, 0x3FU, 0x40U, 0x7FU};
                const std::uint8_t level_offsets[4]{0x40U, 0x41U, 0x3FU, 0x7FU};
                for (unsigned n = 0; n < 4U; ++n) {
                    element[0x28U + n] = filter_offsets[n];
                    element[0x3EU + n] = level_offsets[n];
                }
                element[0x2CU] = 0x47U;
                element[0x2DU] = 0x39U;
                element[0x2EU] = 0x41U;
                element[0x2FU] = 72U;
                element[0x42U] = 5U;
                element[0x44U] = 0x3FU;
                element[0x45U] = 61U;
                element[0x46U] = 12U;
                element[0x4BU] = 63U;
                element[0x4CU] = 32U;
            }
            element[0x0FU] = (i == 0U && e > 0U) ? 0x4FU : 0x40U;
            element[0x10U] = (i == 0U && e == 1U) ? 0x3BU :
                              (i == 0U && e == 2U) ? 0x47U : 0x40U;
            element[0x11U] = 0U;
            element[0x21U] = (i == 0U && e > 0U) ? 10U : 4U;
            element[0x23U] = (i == 0U && e > 0U) ? 61U : 127U;
            element[0x39U] = (i == 0U && e == 0U) ? 110U : 127U;
            element[0x43U] = (i == 0U) ? static_cast<std::uint8_t>(e * 7U) : 7U;
            element[0x47U] = (i == 0U && e > 0U) ? 22U : 46U;
            element[0x48U] = (i == 0U && e == 0U) ? 16U : 63U;
            if (i == 0U && e == 0U) {
                element[0x4DU] = 0x12U;
                element[0x4EU] = 0x34U;
                element[0x4FU] = 0x43U; // +3
            } else if (i == 0U && e == 1U) {
                element[0x4DU] = 0x7FU;
                element[0x4EU] = 0x7FU; // maximum 14-bit offset
                element[0x4FU] = 0x39U; // -7
            } else if (i == 0U && e == 2U) {
                element[0x4DU] = 0x00U;
                element[0x4EU] = 0x7FU;
                element[0x4FU] = 0x47U; // +7
            }
            cursor += 0x50U;
        }
        sub_cpu[cursor++] = 0U;

        auto* main_name = main_cpu.data() + kMainNameTable + i * 12U;
        set_name(main_name, name);
        main_name[11U] = (i == 0U) ? 0x0CU : 0x00U;
    }
    if (cursor != 0x06E2D4U) return EXIT_FAILURE;

    qs300::FactoryVoiceBank bank;
    std::string error;
    if (!bank.load_normalized_regions(main_cpu, sub_cpu, error)) return EXIT_FAILURE;
    if (!bank.ready() || bank.summary().voices != 128U ||
        bank.summary().active_elements != 420U ||
        bank.summary().name_matches != 128U ||
        bank.summary().category_matches != 128U ||
        bank.summary().table_end_offset != 0x06E2D4U)
        return EXIT_FAILURE;

    const auto* voice = bank.voice(1U);
    if (voice == nullptr || voice->name != "CrystaLake" ||
        voice->element_switch_mask != 0x07U || voice->elements.size() != 3U ||
        voice->voice_level != 91U || voice->velocity_sensitivity_depth != 80U ||
        voice->velocity_sensitivity_offset != 48U || voice->reverb_send != 73U ||
        voice->chorus_send != 48U || voice->chorus_to_reverb != 96U ||
        voice->variation_type_msb != 6U ||
        voice->variation_type_lsb != 0U || voice->play_mode != 1U)
        return EXIT_FAILURE;

    if (voice->elements[0].number != 1U || voice->elements[0].wave_number != 215U ||
        voice->elements[0].note_low != 0U || voice->elements[0].note_high != 127U ||
        voice->elements[0].velocity_low != 1U || voice->elements[0].velocity_high != 127U ||
        voice->elements[0].note_shift != 0 || voice->elements[0].detune_cents != 0 ||
        voice->elements[0].address_offset != 0x0934U ||
        voice->elements[0].resonance_sensitivity != 3 ||
        voice->elements[0].raw[0x4DU] != 0x12U ||
        voice->elements[0].raw[0x4EU] != 0x34U ||
        voice->elements[0].filter_curve != 1U ||
        voice->elements[0].lfo_wave != 2U ||
        voice->elements[0].lfo_phase_init != 1U ||
        voice->elements[0].lfo_speed != 63U ||
        voice->elements[0].plfo_delay != 10U ||
        voice->elements[0].plfo_fade_time != 11U ||
        voice->elements[0].lfo_pmd != 12U ||
        voice->elements[0].lfo_fmd != 13U ||
        voice->elements[0].lfo_amd != 14U ||
        voice->elements[0].pitch_eg_depth != 2U ||
        voice->elements[0].peg_depth_velocity_level_sensitivity != 7 ||
        voice->elements[0].peg_depth_velocity_rate_sensitivity != -7 ||
        voice->elements[0].peg_depth_rate_scaling != 1 ||
        voice->elements[0].peg_rates != std::array<std::uint8_t,4>{1U,2U,3U,4U} ||
        voice->elements[0].peg_levels != std::array<std::uint8_t,5>{10U,20U,30U,40U,50U} ||
        voice->elements[0].filter_scaling_breakpoints != std::array<std::uint8_t,4>{1U,2U,3U,4U} ||
        voice->elements[0].filter_scaling_offsets != std::array<std::int16_t,4>{-62,0,1,64} ||
        voice->elements[0].feg_velocity_level_sensitivity != 7 ||
        voice->elements[0].feg_velocity_rate_sensitivity != -7 ||
        voice->elements[0].feg_rate_scaling != 1 ||
        voice->elements[0].feg_rate_scaling_center != 72U ||
        voice->elements[0].feg_rates != std::array<std::uint8_t,4>{5U,6U,7U,8U} ||
        voice->elements[0].feg_levels != std::array<std::uint8_t,5>{11U,22U,33U,44U,55U} ||
        voice->elements[0].level_scaling_breakpoints != std::array<std::uint8_t,4>{4U,5U,6U,7U} ||
        voice->elements[0].level_scaling_offsets != std::array<std::int16_t,4>{1,2,0,64} ||
        voice->elements[0].velocity_curve != 5U ||
        voice->elements[0].aeg_rate_scaling != -1 ||
        voice->elements[0].aeg_rate_scaling_center != 61U ||
        voice->elements[0].aeg_key_on_delay != 12U ||
        voice->elements[0].aeg_decay1_level != 63U ||
        voice->elements[0].aeg_decay2_level != 32U)
        return EXIT_FAILURE;
    if (voice->elements[1].number != 2U || voice->elements[1].wave_number != 227U ||
        voice->elements[1].note_shift != 15 || voice->elements[1].detune_cents != -5 ||
        voice->elements[1].address_offset != 0x3FFFU ||
        voice->elements[1].resonance_sensitivity != -7)
        return EXIT_FAILURE;
    if (voice->elements[2].number != 3U || voice->elements[2].wave_number != 227U ||
        voice->elements[2].note_shift != 15 || voice->elements[2].detune_cents != 7 ||
        voice->elements[2].address_offset != 0x007FU ||
        voice->elements[2].resonance_sensitivity != 7)
        return EXIT_FAILURE;
    if (bank.voice(0U) != nullptr || bank.voice(129U) != nullptr) return EXIT_FAILURE;


    // Connect the factory voice parser to the Wave Number/key-split directory.
    std::vector<std::uint8_t> wave_rom(qs300::Swp00WaveDirectory::kRomBytes, 0U);
    std::size_t descriptor_index = 0U;
    for (std::size_t wave = 0; wave < qs300::Swp00WaveDirectory::kWaveGroupCount; ++wave) {
        put_be16(wave_rom, qs300::Swp00WaveDirectory::kPointerTableBase + wave * 2U,
                 static_cast<std::uint16_t>(
                     descriptor_index * qs300::Swp00WaveDirectory::kDescriptorBytes));
        const std::size_t zone_count = wave < 157U ? 5U : 4U;
        for (std::size_t zone = 0; zone < zone_count; ++zone) {
            const auto offset = qs300::Swp00WaveDirectory::kDescriptorBase +
                                descriptor_index * qs300::Swp00WaveDirectory::kDescriptorBytes;
            wave_rom[offset + 1U] = 60U; // sample root key
            wave_rom[offset + 2U] = 0U;  // sample fine tune
            wave_rom[offset + 4U] = 0x00U;
            wave_rom[offset + 5U] = 0x20U;
            put_be24(wave_rom, offset + 6U, 0x001234U);
            put_be24(wave_rom, offset + 9U, 0x012345U);
            wave_rom[offset + 12U] = 0x80U;
            const auto key_low = static_cast<std::uint8_t>(
                (128U * zone) / zone_count);
            const auto next_low = static_cast<std::uint8_t>(
                (128U * (zone + 1U)) / zone_count);
            wave_rom[offset + 14U] = key_low;
            wave_rom[offset + 15U] = (zone + 1U == zone_count)
                ? 0xFFU : static_cast<std::uint8_t>(next_low - 1U);
            ++descriptor_index;
        }
    }
    put_be16(wave_rom, qs300::Swp00WaveDirectory::kPointerTableBase +
                       qs300::Swp00WaveDirectory::kWaveGroupCount * 2U,
             static_cast<std::uint16_t>(
                 descriptor_index * qs300::Swp00WaveDirectory::kDescriptorBytes));
    if (descriptor_index != qs300::Swp00WaveDirectory::kDescriptorCount)
        return EXIT_FAILURE;

    qs300::Swp00WaveDirectory wave_directory;
    if (!wave_directory.load_normalized_subcpu(wave_rom, error))
        return EXIT_FAILURE;
    qs300::FactoryVoicePlaybackResolver resolver;
    if (!resolver.load(bank, wave_directory, error) || !resolver.ready() ||
        resolver.summary().factory_voices != 128U ||
        resolver.summary().active_elements != 420U)
        return EXIT_FAILURE;

    qs300::FactoryVoiceNotePlan note_plan;
    if (!resolver.resolve(1U, 60U, 100U, note_plan, error) ||
        note_plan.voice_name != "CrystaLake" || note_plan.element_count != 3U ||
        note_plan.reverb_send != 73U || note_plan.chorus_send != 48U ||
        note_plan.chorus_to_reverb != 96U ||
        note_plan.voice_common_meg_commands[0].common_offset != 0x0FU ||
        note_plan.voice_common_meg_commands[0].raw_value != 73U ||
        note_plan.voice_common_meg_commands[0].staging_address != 0x60034DU ||
        note_plan.voice_common_meg_commands[1].raw_value != 48U ||
        note_plan.voice_common_meg_commands[2].common_offset != 0x11U ||
        note_plan.voice_common_meg_commands[2].raw_value != 96U ||
        note_plan.voice_common_meg_commands[2].staging_address != 0x6002CCU ||
        note_plan.voice_common_meg_commands[2].parameter_id != 4U ||
        note_plan.voice_common_meg_commands[2].parameter_group != 3U ||
        note_plan.voice_common_meg_commands[3].raw_value != 0x1234U ||
        note_plan.voice_common_meg_commands[3].staging_address != 0x6002A4U ||
        note_plan.voice_common_meg_commands[8].common_offset != 0x1FU ||
        note_plan.voice_common_meg_commands[8].raw_value != 0x5AU ||
        note_plan.elements[0].element.number != 1U ||
        note_plan.elements[0].descriptor.wave_number != 215U ||
        note_plan.elements[0].descriptor.key_low != 32U ||
        note_plan.elements[0].descriptor.key_high != 63U ||
        note_plan.elements[1].descriptor.wave_number != 227U ||
        note_plan.elements[2].descriptor.wave_number != 227U)
        return EXIT_FAILURE;

    const auto stream = note_plan.elements[0].make_stream_config(0x0800U);
    if (stream.loop_anchor_address != 0x012345U ||
        stream.samples_before_loop != 32U || stream.loop_samples != 0x1234U ||
        stream.initial_phase != 0x8000U || stream.pitch != 0x0800U ||
        stream.format != 0x80U ||
        note_plan.elements[0].address_offset_applied())
        return EXIT_FAILURE;

    if (resolver.resolve(1U, 60U, 0U, note_plan, error) ||
        note_plan.element_count != 0U || error.empty())
        return EXIT_FAILURE;

    // End-to-end factory preset audio path: the ROM-derived Voice record
    // selects three Elements, each resolves to its original AWM2 Wave
    // descriptor, and all three streams reach the SWP00 channel mixer.
    std::vector<std::uint8_t> factory_wave_rom(0x400000U, 0x50U);
    qs300::ReferenceVoiceRenderer factory_renderer;
    if (!factory_renderer.load_factory_bank(bank, wave_directory,
                                             factory_wave_rom, error) ||
        !factory_renderer.factory_voice_mode() ||
        factory_renderer.program_name(0U, 0U, 1U) != "CrystaLake")
        return EXIT_FAILURE;
    factory_renderer.set_program(0U, 0U, 1U);
    std::array<qs300::Swp00VoiceCommonMegCommand,
        qs300::Swp00H8VoiceCommonMegCommandBuilder::kCommandCount> activeCommonCommands{};
    std::uint8_t activeChorusToReverb=0U;
    if(!factory_renderer.copy_active_factory_voice_common_meg_commands(
            activeCommonCommands,activeChorusToReverb) ||
       activeChorusToReverb!=96U ||
       activeCommonCommands[0].raw_value!=73U ||
       activeCommonCommands[2].common_offset!=0x11U ||
       activeCommonCommands[2].raw_value!=96U ||
       activeCommonCommands[2].staging_address!=0x6002CCU ||
       activeCommonCommands[3].raw_value!=0x1234U ||
       activeCommonCommands[8].raw_value!=0x5AU)
        return EXIT_FAILURE;
    if (factory_renderer.note_on(0U, 60U, 100U, 44100.0) != 3U)
        return EXIT_FAILURE;
    const auto factory_frame = factory_renderer.render_sample();
    if ((factory_frame.active_channels & 0x07U) != 0x07U ||
        (factory_frame.fault_channels & 0x07U) != 0U ||
        (factory_frame.dry_left == 0 && factory_frame.dry_right == 0))
        return EXIT_FAILURE;
    if (resolver.resolve(0U, 60U, 100U, note_plan, error) ||
        resolver.resolve(129U, 60U, 100U, note_plan, error))
        return EXIT_FAILURE;

    {
        qs300::FactoryVoiceElementPlan pitch_source{};
        pitch_source.descriptor.raw[1] = 60U;
        pitch_source.descriptor.raw[2] = 0xF6U;
        pitch_source.element.detune_cents = 7;
        if (pitch_source.sample_root_key() != 60U ||
            pitch_source.sample_fine_tune_cents() != -10 ||
            pitch_source.pitch_cents_from_sample_root(72U) != 1197)
            return EXIT_FAILURE;
    }

    // Published Pitch Scaling Rate values are 0..5; Center Note is a MIDI key.
    // Reject malformed factory bytes rather than silently inventing a scale.
    {
        auto invalid_rate = sub_cpu;
        invalid_rate[kSubVoiceTable + 0x3DU + 0x11U] = 6U;
        qs300::FactoryVoiceBank invalid_bank;
        std::string invalid_error;
        if (invalid_bank.load_normalized_regions(main_cpu, invalid_rate, invalid_error) ||
            invalid_bank.ready() ||
            invalid_error.find("Pitch Scaling") == std::string::npos)
            return EXIT_FAILURE;
    }
    {
        auto invalid_center = sub_cpu;
        invalid_center[kSubVoiceTable + 0x3DU + 0x12U] = 0x80U;
        qs300::FactoryVoiceBank invalid_bank;
        std::string invalid_error;
        if (invalid_bank.load_normalized_regions(main_cpu, invalid_center, invalid_error) ||
            invalid_bank.ready() ||
            invalid_error.find("Pitch Scaling") == std::string::npos)
            return EXIT_FAILURE;
    }

    // Corrupting the first record terminator must make the whole bank reject.
    auto malformed = sub_cpu;
    malformed[kSubVoiceTable + 0x3DU + 3U * 0x50U] = 1U;
    qs300::FactoryVoiceBank rejected;
    if (rejected.load_normalized_regions(main_cpu, malformed, error) ||
        rejected.ready() || error.empty())
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
