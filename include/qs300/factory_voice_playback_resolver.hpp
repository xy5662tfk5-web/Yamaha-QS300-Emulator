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
// and note select the original SubCPU AWM2 descriptor. Pitch and AWM2 channel
// registers are intentionally supplied by later firmware-derived stages.
struct FactoryVoiceElementPlan {
    FactoryVoiceElement element{};
    Swp00WaveDescriptor descriptor{};

    // Builds the exact SWP00 stream-address/loop/format portion. pitch_word
    // must come from the pitch translator; no guessed root pitch is inserted.
    Swp00StreamConfig make_stream_config(std::uint16_t pitch_word) const noexcept;

    // H8 routine 0x0B94A reads descriptor bytes 1/2 as sample root key and
    // signed fine tune, then adds the factory Element Detune field.
    std::uint8_t sample_root_key() const noexcept { return descriptor.raw[1]; }
    std::int8_t sample_fine_tune_cents() const noexcept {
        return static_cast<std::int8_t>(descriptor.raw[2]);
    }
    std::int32_t pitch_cents_from_sample_root(std::uint8_t midi_note) const noexcept {
        return (static_cast<std::int32_t>(midi_note) -
                static_cast<std::int32_t>(sample_root_key())) * 100 +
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
// -> key-split AWM2 descriptor directory. It resolves sample selection only;
// it does not claim to have reconstructed H8 pitch/envelope/filter conversion.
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
