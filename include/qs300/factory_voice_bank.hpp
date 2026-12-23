#pragma once

#include "qs300/firmware_rom_set.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

struct FactoryVoiceElement {
    std::uint8_t number{}; // 1..4; retains the original Element Switch bit index
    std::uint16_t wave_number{};
    std::uint8_t note_low{};
    std::uint8_t note_high{};
    std::uint8_t velocity_low{};
    std::uint8_t velocity_high{};
    std::uint8_t filter_curve{};
    std::uint8_t lfo_wave{};
    std::uint8_t lfo_phase_init{};
    std::uint8_t lfo_speed{};
    std::uint8_t plfo_delay{};
    std::uint8_t plfo_fade_time{};
    std::uint8_t lfo_pmd{};
    std::uint8_t lfo_fmd{};
    std::uint8_t lfo_amd{};
    std::int16_t note_shift{};
    std::int16_t detune_cents{};
    std::uint8_t pitch_scaling_rate{};
    std::uint8_t pitch_scaling_center{};
    std::uint8_t pitch_eg_depth{};
    std::int16_t peg_depth_velocity_level_sensitivity{};
    std::int16_t peg_depth_velocity_rate_sensitivity{};
    std::int16_t peg_depth_rate_scaling{};
    std::uint8_t peg_rate_scaling_center{};
    std::array<std::uint8_t, 4> peg_rates{};
    std::array<std::uint8_t, 5> peg_levels{};
    std::uint8_t filter_resonance{};
    std::uint8_t filter_velocity_sensitivity{};
    std::uint8_t filter_cutoff{};
    std::array<std::uint8_t, 4> filter_scaling_breakpoints{};
    std::array<std::int16_t, 4> filter_scaling_offsets{};
    std::int16_t feg_velocity_level_sensitivity{};
    std::int16_t feg_velocity_rate_sensitivity{};
    std::int16_t feg_rate_scaling{};
    std::uint8_t feg_rate_scaling_center{};
    std::array<std::uint8_t, 4> feg_rates{};
    std::array<std::uint8_t, 5> feg_levels{};
    std::uint8_t element_level{};
    std::array<std::uint8_t, 4> level_scaling_breakpoints{};
    std::array<std::int16_t, 4> level_scaling_offsets{};
    std::uint8_t velocity_curve{};
    std::uint8_t pan{};
    std::int16_t aeg_rate_scaling{};
    std::uint8_t aeg_rate_scaling_center{};
    std::uint8_t aeg_key_on_delay{};
    std::uint8_t aeg_attack_rate{};
    std::uint8_t aeg_decay1_rate{};
    std::uint8_t aeg_decay2_rate{};
    std::uint8_t aeg_release_rate{};
    std::uint8_t aeg_decay1_level{};
    std::uint8_t aeg_decay2_level{};
    std::uint16_t address_offset{}; // 14-bit; raw Element bytes 0x4D..0x4E
    std::int16_t resonance_sensitivity{}; // signed -7..+7; Element byte 0x4F
    std::array<std::uint8_t, 0x50> raw{};
};

struct FactoryNormalVoice {
    std::uint8_t slot{}; // Yamaha factory slot, 1..128
    std::string name;    // name stored with the SubCPU record
    std::string main_cpu_name;
    std::uint8_t category{};
    std::uint8_t element_switch_mask{};
    std::uint8_t voice_level{};
    std::uint8_t velocity_sensitivity_depth{};
    std::uint8_t velocity_sensitivity_offset{};
    std::uint8_t reverb_send{};
    std::uint8_t chorus_send{};
    std::uint8_t chorus_to_reverb{};
    std::uint8_t variation_type_msb{};
    std::uint8_t variation_type_lsb{};
    std::uint8_t play_mode{};
    std::size_t rom_offset{};
    std::size_t record_length{};
    bool name_matches_main_cpu{};
    std::array<std::uint8_t, 0x3D> common_raw{};
    std::vector<FactoryVoiceElement> elements;
};

struct FactoryVoiceBankSummary {
    std::size_t voices{};
    std::size_t active_elements{};
    std::size_t name_matches{};
    std::size_t category_matches{};
    std::size_t table_end_offset{};
};

class FactoryVoiceBank final {
public:
    // FirmwareRomSet must have passed the raw-chip and assembled-region checks.
    bool load(const FirmwareRomSet& firmware, std::string& error);

    // The supplied regions must already have MAME's ROM_LOAD16_WORD_SWAP
    // transform applied. This overload is also used by deterministic tests.
    bool load_normalized_regions(const std::vector<std::uint8_t>& main_cpu,
                                 const std::vector<std::uint8_t>& sub_cpu,
                                 std::string& error);

    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }
    const FactoryVoiceBankSummary& summary() const noexcept { return m_summary; }
    const std::vector<FactoryNormalVoice>& voices() const noexcept { return m_voices; }
    const FactoryNormalVoice* voice(std::uint8_t slot) const noexcept;

private:
    bool m_ready{};
    FactoryVoiceBankSummary m_summary{};
    std::vector<FactoryNormalVoice> m_voices;
};

} // namespace qs300
