#pragma once

#include "qs300/reference_voice_bank.hpp"
#include "qs300/swp00_h8_effect_runtime.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {

enum class Swp00H8NoteOnFallbackReason : std::uint8_t {
    None,
    NoEventContext,
    RuntimeUnavailable,
    PipelineRejected,
    NoNoteRecord,
    AttenuationUnavailable,
    RendererRejected
};

struct Swp00H8NoteOnRouteResult {
    std::size_t started_voice_count{};
    Swp00H8NoteOnFallbackReason fallback_reason{
        Swp00H8NoteOnFallbackReason::NoEventContext};
    bool pipeline_attempted{};
    bool note_record_found{};
    bool attenuation_values_valid{};
    bool h8_effects_applied{};
    bool h8_pitch_correction_applied{};
    bool h8_velocity_adjustment_applied{};
    std::uint8_t h8_adjusted_velocity{};
    bool ordinary_note_fallback{};
};

// One note-on decision point for JUCE and core tests. The H8 input is an
// explicit event context supplied by an upstream decoder; MIDI channel numbers
// are never guessed to be Yamaha routing tags. Missing/invalid context keeps
// the ordinary AWM2 note path alive.
class Swp00H8NoteOnRouter final {
public:
    std::size_t note_on(
        ReferenceVoiceRenderer& renderer,
        const Swp00H8EffectRuntime* h8_runtime,
        const Swp00H8NoteEffectPipelineInput* h8_input,
        std::uint8_t midi_channel,
        std::uint8_t key,
        std::uint8_t velocity,
        double sample_rate,
        Swp00H8NoteOnRouteResult& result,
        std::string& error) const;

    // Real-time safe consumer for a result computed before the audio callback.
    // It performs no string work or H8 pipeline processing on the audio thread.
    std::size_t note_on_precalculated(
        ReferenceVoiceRenderer& renderer,
        bool pipeline_attempted,
        bool note_record_found,
        bool attenuation_values_valid,
        const Swp00H8EffectSendOutput* attenuation,
        Swp00H8NoteOnFallbackReason fallback_reason,
        std::uint8_t midi_channel,
        std::uint8_t key,
        std::uint8_t velocity,
        double sample_rate,
        Swp00H8NoteOnRouteResult& result,
        std::int16_t h8_pitch_correction_cents = 0,
        bool h8_pitch_correction_valid = false,
        std::uint8_t h8_adjusted_velocity = 0U,
        bool h8_adjusted_velocity_valid = false) const noexcept;
};

} // namespace qs300
