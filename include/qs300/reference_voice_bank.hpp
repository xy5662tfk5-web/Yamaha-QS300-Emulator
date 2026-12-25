#pragma once

#include "qs300/swp00_voice_runtime.hpp"
#include "qs300/swp00_meg_processor.hpp"
#include "qs300/swp00_meg_firmware_loader.hpp"
#include "qs300/factory_voice_playback_resolver.hpp"
#include "qs300/swp00_h8_voice_common_meg.hpp"
#include "qs300/swp00_h8_part_meg_effect_refresh.hpp"
#include "qs300/swp00_h8_part_meg_selector_resolver.hpp"
#include "qs300/swp00_h8_global_meg_selector_resolver.hpp"
#include "qs300/swp00_h8_part_note_page_resolver.hpp"
#include "qs300/swp00_h8_effect_send.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace qs300 {

class Swp00H8EffectRuntime;

struct ReferenceSample {
    std::string id;
    std::uint32_t data_address{};
    std::uint32_t encoded_bytes{};
    std::uint32_t loop_anchor_address{};
    std::uint16_t samples_before_loop{};
    std::uint16_t loop_samples{};
    std::uint8_t format_control{};
};

struct ReferenceVoiceZone {
    std::string id;
    std::uint8_t bank_msb{};
    std::uint8_t bank_lsb{};
    std::uint8_t program{}; // 1..128 in the RuntimeBundle selector namespace
    std::uint8_t key_low{};
    std::uint8_t key_high{};
    std::uint8_t velocity_low{};
    std::uint8_t velocity_high{};
    std::uint8_t root_key{};
    std::int16_t fine_tune_cents{};
    std::uint16_t root_pitch_word{0x0800};
    std::uint8_t element{};
    std::size_t sample_index{};
    std::array<std::uint8_t, 16> awm2_registers{};
};

// Confirms that a catalog sample's declared dataAddress matches the byte
// position reached by SWP00's loop-anchor + pre-loop sample addressing rules.
// format_control is the SWP00 register value (top two bits select sample format).
bool swp00_sample_address_matches(std::uint32_t data_address,
                                  std::uint32_t encoded_bytes,
                                  std::uint32_t loop_anchor_address,
                                  std::uint16_t samples_before_loop,
                                  std::uint8_t format_control,
                                  std::size_t wave_rom_bytes) noexcept;

struct ReferenceVoiceBankSummary {
    std::size_t wave_rom_bytes{};
    std::uint32_t wave_rom_crc32{};
    std::size_t sample_records{};
    std::size_t voice_zones{};
    std::size_t selectors{};
};

// Loads the private RuntimeBundle format used for QS300 community/reference
// voice audition. It is not a Yamaha factory voice bank. Each zone carries
// its source/evidence and the 16-byte AWM2 control profile in voices.psv.
class ReferenceVoiceBank final {
public:
    bool load_directory(const std::filesystem::path& directory, std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_ready; }
    const ReferenceVoiceBankSummary& summary() const noexcept { return m_summary; }
    std::string program_name(std::uint8_t bank_msb, std::uint8_t bank_lsb,
                             std::uint8_t program) const;
    const std::vector<std::uint8_t>& wave_rom() const noexcept { return m_wave_rom; }
    const ReferenceSample* sample(std::size_t index) const noexcept;

    std::size_t find_zones(std::uint8_t bank_msb,
                           std::uint8_t bank_lsb,
                           std::uint8_t program,
                           std::uint8_t key,
                           std::uint8_t velocity,
                           std::array<const ReferenceVoiceZone*, 4>& matches) const noexcept;

private:
    static std::uint32_t selector_key(std::uint8_t bank_msb,
                                      std::uint8_t bank_lsb,
                                      std::uint8_t program) noexcept;

    bool m_ready{};
    ReferenceVoiceBankSummary m_summary{};
    std::vector<std::uint8_t> m_wave_rom;
    std::vector<ReferenceSample> m_samples;
    std::unordered_map<std::uint32_t, std::vector<ReferenceVoiceZone>> m_zones;
    std::unordered_map<std::uint32_t, std::string> m_voice_names;
};

struct ReferenceRenderFrame {
    std::int32_t dry_left{};
    std::int32_t dry_right{};
    std::uint32_t active_channels{};
    std::uint32_t fault_channels{};
};

class ReferenceVoiceRenderer final {
public:
    ReferenceVoiceRenderer() noexcept;
    bool load_bundle(const std::filesystem::path& directory, std::string& error);
    bool load_factory_firmware(const FirmwareRomSet& firmware, std::string& error);
    bool load_factory_bank(const FactoryVoiceBank& voices,
                           const Swp00WaveDirectory& waves,
                           const std::vector<std::uint8_t>& wave_rom,
                           std::string& error);
    bool load_factory_bank(const FactoryVoiceBank& voices,
                           const Swp00WaveDirectory& waves,
                           const std::vector<std::uint8_t>& wave_rom,
                           const std::vector<std::uint8_t>& normalized_sub_cpu,
                           std::string& error);
    bool bundle_ready() const noexcept { return m_bank.ready() || m_factory_resolver.ready(); }
    bool factory_voice_mode() const noexcept { return m_factory_resolver.ready(); }
    const ReferenceVoiceBankSummary& summary() const noexcept { return m_bank.summary(); }
    std::string program_name(std::uint8_t bank_msb, std::uint8_t bank_lsb,
                             std::uint8_t program) const;

    void set_program(std::uint8_t bank_msb, std::uint8_t bank_lsb,
                     std::uint8_t program) noexcept;
    bool load_meg_registers(const Swp00MegRegisterFile& registers) noexcept;
    // Copy the active program's MEG register image, update it, then call
    // update_meg_registers() to apply live values without resetting DSP tails.
    bool copy_active_meg_registers(Swp00MegRegisterFile& registers) const noexcept;
    bool update_meg_registers(const Swp00MegRegisterFile& registers) noexcept;
    // Apply H8-computed coefficients to the current active program image and
    // commit them to the running MEG without resetting its delay/filter state.
    // Call on the renderer's owning/audio thread, not concurrently with render_sample().
    bool apply_part_meg_effect_shadow(
        const Swp00H8PartMegEffectRefresh& refresh,
        const Swp00H8PartMegEffectShadow& shadow,
        Swp00H8PartMegEffectRegisterWriteResult& result,
        std::string& error) noexcept;
    bool apply_part_meg_reverb_shadow(
        const Swp00H8PartMegEffectRefresh& refresh,
        const Swp00H8PartMegEffectShadow& shadow,
        Swp00H8PartMegEffectRegisterWriteResult& result,
        std::string& error) noexcept;
    bool apply_part_meg_chorus_shadow(
        const Swp00H8PartMegEffectRefresh& refresh,
        const Swp00H8PartMegEffectShadow& shadow,
        Swp00H8PartMegEffectRegisterWriteResult& result,
        std::string& error) noexcept;
    // Resolve the MIDI/routing tag to its current 0x120-byte PartState,
    // replay the H8 0x114D8 selector + 0x17CC6 refresh for that one part,
    // persist the selector side effects back into the snapshot, and update
    // the live MEG register file without resetting DSP delay/filter history.
    // runtime_context supplies the global H8 RAM/descriptor fields; its
    // part_state member is replaced by the selected snapshot record.
    // Runtime-owned variant: copies the authoritative imported 32-slot
    // PartState snapshot, applies the selected MIDI part's H8 selector/MEG
    // refresh, then writes the modified snapshot back into the same runtime.
    // Call on the renderer/runtime owning thread, not concurrently with audio.
    bool apply_h8_part_meg_refresh_for_midi_part(
        Swp00H8EffectRuntime& h8_runtime,
        std::uint8_t midi_status,
        std::uint8_t routing_tag,
        const Swp00H8PartMegSelectorInputs& runtime_context,
        const Swp00H8PartMegSelectorResolver& selector_resolver,
        const Swp00H8PartMegEffectRefresh& refresh,
        Swp00PartStateSlotSelection& selection,
        Swp00H8PartMegSelectorResult& selector_result,
        Swp00H8PartMegEffectShadow& shadow,
        Swp00H8PartMegEffectRegisterWriteResult& write_result,
        bool& refresh_applied,
        std::string& error) noexcept;

    bool apply_h8_part_meg_refresh_for_midi_part(
        const Swp00PartStateSlotMap& slot_map,
        Swp00H8PartStateSnapshot& part_state_snapshot,
        std::uint8_t midi_status,
        std::uint8_t routing_tag,
        const Swp00H8PartMegSelectorInputs& runtime_context,
        const Swp00H8PartMegSelectorResolver& selector_resolver,
        const Swp00H8PartMegEffectRefresh& refresh,
        Swp00PartStateSlotSelection& selection,
        Swp00H8PartMegSelectorResult& selector_result,
        Swp00H8PartMegEffectShadow& shadow,
        Swp00H8PartMegEffectRegisterWriteResult& write_result,
        bool& refresh_applied,
        std::string& error) noexcept;

    bool apply_h8_part_meg_refresh(
        const Swp00H8PartMegSelectorResolver& selector_resolver,
        Swp00H8PartMegSelectorInputs& selector_input,
        const Swp00H8PartMegEffectRefresh& refresh,
        Swp00H8PartMegSelectorResult& selector_result,
        Swp00H8PartMegEffectShadow& shadow,
        Swp00H8PartMegEffectRegisterWriteResult& write_result,
        bool& refresh_applied,
        std::string& error) noexcept;

    static constexpr std::size_t kH8PartMegContextCount = 32U;
    bool apply_h8_part_meg_refresh_all(
        const Swp00H8PartMegSelectorResolver& selector_resolver,
        std::array<Swp00H8PartMegSelectorInputs,kH8PartMegContextCount>& contexts,
        const Swp00H8PartMegEffectRefresh& refresh,
        std::array<Swp00H8PartMegSelectorResult,kH8PartMegContextCount>& selector_results,
        std::array<Swp00H8PartMegEffectShadow,kH8PartMegContextCount>& shadows,
        std::array<Swp00H8PartMegEffectRegisterWriteResult,kH8PartMegContextCount>& write_results,
        std::size_t& refreshes_applied,
        std::string& error) noexcept;

    // Full H8 global path: resolve 0x60FDBA, propagate it into every part
    // context, and enter the 0x11488 32-slot loop only for the 0x1514E
    // scaled-parameter source. The 0x100BC descriptor copy updates only the
    // global selector and does not invoke that loop.
    bool apply_h8_global_meg_selector_refresh_all(
        const Swp00H8GlobalMegSelectorResolver& global_resolver,
        const Swp00H8GlobalMegSelectorInputs& global_input,
        const Swp00H8PartMegSelectorResolver& selector_resolver,
        std::array<Swp00H8PartMegSelectorInputs,kH8PartMegContextCount>& contexts,
        const Swp00H8PartMegEffectRefresh& refresh,
        Swp00H8GlobalMegSelectorResult& global_result,
        std::array<Swp00H8PartMegSelectorResult,kH8PartMegContextCount>& selector_results,
        std::array<Swp00H8PartMegEffectShadow,kH8PartMegContextCount>& shadows,
        std::array<Swp00H8PartMegEffectRegisterWriteResult,kH8PartMegContextCount>& write_results,
        std::size_t& refreshes_applied,
        bool& context_loop_entered,
        std::string& error) noexcept;
    bool meg_configured() const noexcept { return m_meg.configured(); }

    // Copy the nine H8 Voice Common MEG staging commands for the current
    // factory program. They are command inputs, not final DSP coefficients.
    bool copy_active_factory_voice_common_meg_commands(
        std::array<Swp00VoiceCommonMegCommand,
                   Swp00H8VoiceCommonMegCommandBuilder::kCommandCount>& commands,
        std::uint8_t& chorus_to_reverb) const noexcept;
    void set_controls(std::uint8_t cutoff, std::uint8_t resonance,
                      std::uint8_t attack, std::uint8_t release) noexcept;
    std::size_t note_on(std::uint8_t midi_channel, std::uint8_t key,
                        std::uint8_t velocity, double sample_rate) noexcept;
    // Starts the note using H8-computed per-note AWM2 bus attenuations
    // (0x2A Reverb, 0x2B Dry, 0x2C Chorus, 0x2D Variation).
    std::size_t note_on_with_effect_sends(
        std::uint8_t midi_channel, std::uint8_t key,
        std::uint8_t velocity, double sample_rate,
        const Swp00H8EffectSendOutput& effect_sends) noexcept;
    void note_off(std::uint8_t midi_channel, std::uint8_t key) noexcept;
    void set_pitch_bend(std::uint8_t midi_channel, std::uint16_t value) noexcept;
    void set_pitch_bend_sensitivity(std::uint8_t midi_channel, std::uint8_t semitones) noexcept;
    void set_sustain(std::uint8_t midi_channel, bool down) noexcept;
    void all_notes_off(int midi_channel = -1) noexcept;
    void all_sound_off(int midi_channel = -1) noexcept;

    // Load the 1,201-word pitch mantissa curve from the normalized SubCPU ROM
    // returned by a successfully verified FirmwareRomSet.
    bool load_firmware_pitch_curve(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                  std::string& error);
    bool firmware_pitch_curve_ready() const noexcept { return m_firmware_pitch_curve_ready; }
    std::uint16_t transpose_pitch_word_from_firmware(std::uint16_t root_pitch_word,
                                                      double cents) const noexcept;

    ReferenceRenderFrame render_sample() noexcept;
    void reset() noexcept;

    static std::array<std::uint8_t, 16> apply_control_overrides(
        const std::array<std::uint8_t, 16>& base,
        std::uint8_t cutoff, std::uint8_t resonance,
        std::uint8_t attack) noexcept;
    static std::uint8_t release_speed_register(std::uint8_t release) noexcept;

    static std::uint16_t transpose_pitch_word(std::uint16_t root_pitch_word,
                                               double cents) noexcept;

private:
    std::size_t note_on_internal(
        std::uint8_t midi_channel, std::uint8_t key,
        std::uint8_t velocity, double sample_rate,
        const Swp00H8EffectSendOutput* effect_sends) noexcept;
    std::size_t factory_note_on(
        std::uint8_t midi_channel, std::uint8_t key,
        std::uint8_t velocity, double sample_rate,
        const Swp00H8EffectSendOutput* effect_sends) noexcept;
    static std::array<std::uint8_t, 16> factory_element_registers(
        const FactoryVoiceNotePlan& voice,
        const FactoryVoiceElement& element) noexcept;

    struct VoiceSlot {
        Swp00VoiceRuntime runtime;
        std::uint32_t age{};
        std::uint8_t midi_channel{};
        std::uint8_t midi_note{};
        std::uint16_t base_pitch_word{0x0800U};
        double base_cents{};
        bool key_down{};
        bool sustain_held{};
    };

    VoiceSlot& allocate_slot() noexcept;
    void update_channel_pitch_bend(std::uint8_t midi_channel) noexcept;

    ReferenceVoiceBank m_bank;
    FactoryVoicePlaybackResolver m_factory_resolver;
    std::vector<std::uint8_t> m_factory_wave_rom;
    std::array<Swp00MegRegisterFile, 128> m_factory_meg_profiles{};
    std::array<Swp00MegAuxiliaryParameters, 128> m_factory_meg_aux_profiles{};
    std::array<std::uint8_t, 128> m_factory_send_attenuation{};
    std::array<std::array<Swp00VoiceCommonMegCommand,
                          Swp00H8VoiceCommonMegCommandBuilder::kCommandCount>,
               128> m_factory_voice_common_meg_commands{};
    std::array<std::uint8_t,128> m_factory_chorus_to_reverb{};
    bool m_factory_voice_common_meg_ready{};
    bool m_factory_meg_profiles_ready{};
    std::uint8_t m_factory_meg_program{};
    Swp00MegProcessor m_meg;
    Swp00MegRegisterFile m_active_meg_registers{};
    std::array<VoiceSlot, 32> m_slots{};
    std::uint8_t m_bank_msb{127};
    std::uint8_t m_bank_lsb{};
    std::uint8_t m_program{1};
    std::uint8_t m_cutoff{127};
    std::uint8_t m_resonance{111};
    std::uint8_t m_attack{0};
    std::uint8_t m_release{64};
    std::array<bool, 16> m_sustain{};
    std::array<std::uint8_t, 16> m_pitch_bend_sensitivity{};
    std::array<std::uint16_t, 16> m_pitch_wheel{};
    std::array<std::uint16_t, 1201> m_firmware_pitch_curve{};
    bool m_firmware_pitch_curve_ready{};
    std::uint32_t m_sample_counter{};
    std::uint32_t m_age_counter{};
};

} // namespace qs300
