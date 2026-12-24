#include "qs300/factory_voice_playback_resolver.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

namespace qs300 {

Swp00StreamConfig FactoryVoiceElementPlan::make_stream_config(
    std::uint16_t pitch_word) const noexcept {
    Swp00StreamConfig stream{};
    stream.loop_anchor_address = descriptor.loop_anchor_address;
    stream.samples_before_loop = descriptor.samples_before_loop;
    stream.loop_samples = static_cast<std::uint16_t>(
        std::min<std::uint32_t>(descriptor.loop_samples, 0xFFFFU));
    stream.initial_phase = 0x8000U;
    stream.pitch = pitch_word;
    stream.format = descriptor.format_control;
    return stream;
}

bool FactoryVoicePlaybackResolver::load(const FirmwareRomSet& firmware,
                                        std::string& error) {
    clear();
    if (!firmware.ready()) {
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }

    FactoryVoiceBank voices;
    Swp00WaveDirectory waves;
    if (!voices.load(firmware, error) || !waves.load(firmware, error)) {
        clear();
        return false;
    }
    return load(voices, waves, error);
}

bool FactoryVoicePlaybackResolver::load(const FactoryVoiceBank& voices,
                                        const Swp00WaveDirectory& waves,
                                        std::string& error) {
    clear();
    error.clear();
    if (!voices.ready()) {
        error = "Factory Voice bank is not ready";
        return false;
    }
    if (!waves.ready()) {
        error = "QS300 AWM2 Wave Number directory is not ready";
        return false;
    }

    m_voices = voices;
    m_waves = waves;
    m_summary.factory_voices = m_voices.summary().voices;
    m_summary.active_elements = m_voices.summary().active_elements;
    m_summary.wave_number_groups = m_waves.summary().wave_group_count;
    m_summary.wave_descriptors = m_waves.summary().descriptor_count;
    m_ready = true;
    return true;
}

void FactoryVoicePlaybackResolver::clear() noexcept {
    m_ready = false;
    m_summary = {};
    m_voices.clear();
    m_waves.clear();
}

bool FactoryVoicePlaybackResolver::resolve(
    std::uint8_t voice_slot, std::uint8_t midi_note, std::uint8_t velocity,
    FactoryVoiceNotePlan& plan, std::string& error) const {
    plan = {};
    error.clear();
    if (!m_ready) {
        error = "Factory Voice playback resolver is not loaded";
        return false;
    }
    if (midi_note > 127U || velocity == 0U || velocity > 127U) {
        error = "MIDI note must be 0..127 and velocity must be 1..127";
        return false;
    }

    const auto* voice = m_voices.voice(voice_slot);
    if (voice == nullptr) {
        error = "Factory Voice slot must be in the range 1..128";
        return false;
    }

    plan.voice_slot = voice_slot;
    plan.midi_note = midi_note;
    plan.velocity = velocity;
    plan.voice_name = voice->name;
    plan.voice_level = voice->voice_level;
    plan.reverb_send = voice->reverb_send;
    plan.chorus_send = voice->chorus_send;
    plan.chorus_to_reverb = voice->chorus_to_reverb;
    plan.variation_type_msb = voice->variation_type_msb;
    plan.variation_type_lsb = voice->variation_type_lsb;
    Swp00H8VoiceCommonMegCommandBuilder voice_common_builder;
    if (!voice_common_builder.build(*voice,plan.voice_common_meg_commands,error)) {
        plan={};
        return false;
    }

    for (const auto& element : voice->elements) {
        if (midi_note < element.note_low || midi_note > element.note_high ||
            velocity < element.velocity_low || velocity > element.velocity_high)
            continue;

        const auto* descriptor = m_waves.select(element.wave_number, midi_note);
        if (descriptor == nullptr) {
            error = "No AWM2 descriptor for factory Voice " + voice->name +
                    ", Element " + std::to_string(element.number) +
                    ", Wave Number " + std::to_string(element.wave_number) +
                    ", MIDI note " + std::to_string(midi_note);
            plan = {};
            return false;
        }
        if (descriptor->loop_samples > 0xFFFFU) {
            error = "Selected AWM2 loop length exceeds the SWP00 16-bit stream field";
            plan = {};
            return false;
        }

        auto& selected = plan.elements[plan.element_count++];
        selected.element = element;
        selected.descriptor = *descriptor;
    }
    return true;
}

std::string FactoryVoicePlaybackResolver::voice_name(
    std::uint8_t voice_slot) const {
    const auto* voice = m_voices.voice(voice_slot);
    return voice != nullptr ? voice->name : std::string{};
}

} // namespace qs300
