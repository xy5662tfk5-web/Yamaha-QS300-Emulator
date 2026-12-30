#pragma once

#include "qs300/factory_voice_bank.hpp"
#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_sample_stream.hpp"
#include "qs300/swp00_h8_voice_common_meg.hpp"
#include "qs300/swp00_wave_directory.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {

// Fully resolved factory Element for one key/velocity event. The Wave Number
// and note select the original SubCPU AWM2 descriptor. The documented Yamaha
// pitch-scaling rate/center-note fields are applied to baseline sample pitch;
// PEG/FEG and the remaining H8-derived conversions are separate stages.
struct FactoryVoiceElementPlan {
    FactoryVoiceElement element{};
    Swp00WaveDescriptor descriptor{};

    // Builds the exact SWP00 stream-address/loop/format portion. pitch_word
    // must come from the pitch translator; no guessed root pitch is inserted.
    Swp00StreamConfig make_stream_config(std::uint16_t pitch_word) const noexcept;

    // H8 routine 0x0B94A reads descriptor bytes 1/2 as sample root key and
    // signed fine tune, then adds the factory Element Detune field. Yamaha's
    // Element Pitch Scaling Rate (0x11) selects 100/50/20/10/5/0 percent
    // keyboard tracking around Center Note (0x12).
    std::uint8_t sample_root_key() const noexcept { return descriptor.raw[1]; }
    std::int8_t sample_fine_tune_cents() const noexcept {
        return static_cast<std::int8_t>(descriptor.raw[2]);
    }
    std::int32_t pitch_cents_from_sample_root(std::uint8_t midi_note) const noexcept {
        constexpr std::array<std::int32_t, 6> tracking_percent{
            100, 50, 20, 10, 5, 0
        };
        // FactoryVoiceBank rejects codes outside 0..5 before a plan can be made.
        const auto tracking = tracking_percent[element.pitch_scaling_rate];
        const auto center = static_cast<std::int32_t>(element.pitch_scaling_center);
        const auto root = static_cast<std::int32_t>(sample_root_key());
        const auto key = static_cast<std::int32_t>(midi_note);
        const auto center_pitch_from_root = (center - root) * 100;
        const auto scaled_key_distance = (key - center) * tracking;
        return center_pitch_from_root + scaled_key_distance +
               static_cast<std::int32_t>(sample_fine_tune_cents()) +
               static_cast<std::int32_t>(element.detune_cents);
    }

    // The factory Element's 14-bit Address Offset is retained in element.
    // Firmware conversion/application is not yet established.
    bool address_offset_applied() const noexcept { return false; }
};

struct FactoryVoiceNotePlan {
    std::uint8_t voice_slot{};
    std::uint8_t midi_note{};
    std::uint8_t velocity{};
    std::string voice_name;
    std::uint8_t voice_level{};
    std::uint8_t reverb_send{};
    std::uint8_t chorus_send{};
    std::uint8_t chorus_to_reverb{};
    std::uint8_t variation_type_msb{};
    std::uint8_t variation_type_lsb{};
    // The nine H8 Voice Common MEG staging commands are preserved with the
    // selected factory note plan. They are inputs to the later runtime
    // dispatcher, not final DSP register values.
    std::array<Swp00VoiceCommonMegCommand,
               Swp00H8VoiceCommonMegCommandBuilder::kCommandCount>
        voice_common_meg_commands{};
    std::array<FactoryVoiceElementPlan, 4> elements{};
    std::size_t element_count{};
};

struct FactoryVoicePlaybackResolverSummary {
    std::size_t factory_voices{};
    std::size_t active_elements{};
    std::size_t wave_number_groups{};
    std::size_t wave_descriptors{};
};

// Connects the verified factory Voice ROM parser to the verified Wave Number
// -> key-split AWM2 descriptor directory. It resolves sample selection and
// documented baseline pitch scaling; H8 PEG/FEG/envelope/filter conversion
// and exact SWP00 register generation remain separate stages.
class FactoryVoicePlaybackResolver final {
public:
    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load(const FactoryVoiceBank& voices,
              const Swp00WaveDirectory& waves,
              std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_ready; }
    const FactoryVoicePlaybackResolverSummary& summary() const noexcept {
        return m_summary;
    }

    // voice_slot is Yamaha's 1..128 factory Normal Voice slot.
    // Returns true with element_count=0 when this Voice has no active Element
    // at the requested key/velocity.
    bool resolve(std::uint8_t voice_slot, std::uint8_t midi_note,
                 std::uint8_t velocity, FactoryVoiceNotePlan& plan,
                 std::string& error) const;
    std::string voice_name(std::uint8_t voice_slot) const;

private:
    bool m_ready{};
    FactoryVoicePlaybackResolverSummary m_summary{};
    FactoryVoiceBank m_voices;
    Swp00WaveDirectory m_waves;
};

} // namespace qs300
