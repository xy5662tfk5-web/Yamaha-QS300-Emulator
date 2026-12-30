#include "qs300/swp00_h8_note_on_router.hpp"

namespace qs300 {

std::size_t Swp00H8NoteOnRouter::note_on(
    ReferenceVoiceRenderer& renderer,
    const Swp00H8EffectRuntime* h8_runtime,
    const Swp00H8NoteEffectPipelineInput* h8_input,
    std::uint8_t midi_channel,
    std::uint8_t key,
    std::uint8_t velocity,
    double sample_rate,
    Swp00H8NoteOnRouteResult& result,
    std::string& error) const {
    result={};
    error.clear();

    if(h8_runtime==nullptr || h8_input==nullptr) {
        result.fallback_reason=Swp00H8NoteOnFallbackReason::NoEventContext;
    } else if(!h8_runtime->has_part_state_snapshot()) {
        result.fallback_reason=Swp00H8NoteOnFallbackReason::RuntimeUnavailable;
    } else {
        Swp00H8NoteEffectPipelineResult pipeline{};
        result.pipeline_attempted=true;
        if(!h8_runtime->process_note(*h8_input,pipeline,error)) {
            result.fallback_reason=Swp00H8NoteOnFallbackReason::PipelineRejected;
        } else {
            result.note_record_found=pipeline.note_record_found;
            result.attenuation_values_valid=pipeline.attenuation_values_valid;
            if(pipeline.note_record_found &&
               h8_input->velocity_is_pre_normalization) {
                result.h8_adjusted_velocity=pipeline.note_record.adjusted_velocity;
                result.h8_velocity_adjustment_applied=true;
            }
            const auto effective_velocity=result.h8_velocity_adjustment_applied
                ? result.h8_adjusted_velocity : velocity;
            if(!pipeline.note_record_found) {
                result.fallback_reason=Swp00H8NoteOnFallbackReason::NoNoteRecord;
            } else if(!pipeline.attenuation_values_valid) {
                result.fallback_reason=Swp00H8NoteOnFallbackReason::AttenuationUnavailable;
            } else {
                const auto started=renderer.note_on_with_effect_sends(
                    midi_channel,key,effective_velocity,sample_rate,pipeline.attenuation);
                if(started!=0U) {
                    result.started_voice_count=started;
                    result.h8_effects_applied=true;
                    result.fallback_reason=Swp00H8NoteOnFallbackReason::None;
                    return started;
                }
                result.fallback_reason=Swp00H8NoteOnFallbackReason::RendererRejected;
            }
        }
    }

    result.ordinary_note_fallback=true;
    const auto fallback_velocity=result.h8_velocity_adjustment_applied
        ? result.h8_adjusted_velocity : velocity;
    result.started_voice_count=renderer.note_on(
        midi_channel,key,fallback_velocity,sample_rate);
    return result.started_voice_count;
}

std::size_t Swp00H8NoteOnRouter::note_on_precalculated(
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
    std::int16_t h8_pitch_correction_cents,
    bool h8_pitch_correction_valid,
    std::uint8_t h8_adjusted_velocity,
    bool h8_adjusted_velocity_valid) const noexcept {
    result={};
    result.pipeline_attempted=pipeline_attempted;
    result.note_record_found=note_record_found;
    result.attenuation_values_valid=attenuation_values_valid;
    result.h8_velocity_adjustment_applied=
        pipeline_attempted && note_record_found && h8_adjusted_velocity_valid;
    result.h8_adjusted_velocity=result.h8_velocity_adjustment_applied
        ? h8_adjusted_velocity : velocity;
    const auto effective_velocity=result.h8_velocity_adjustment_applied
        ? result.h8_adjusted_velocity : velocity;

    if(attenuation_values_valid && attenuation!=nullptr) {
        const auto started=renderer.note_on_with_effect_sends(
            midi_channel,key,effective_velocity,sample_rate,*attenuation,
            h8_pitch_correction_valid ? h8_pitch_correction_cents : 0);
        if(started!=0U) {
            result.started_voice_count=started;
            result.fallback_reason=Swp00H8NoteOnFallbackReason::None;
            result.h8_effects_applied=true;
            result.h8_pitch_correction_applied=h8_pitch_correction_valid;
            return started;
        }
        result.fallback_reason=Swp00H8NoteOnFallbackReason::RendererRejected;
    } else {
        result.fallback_reason=fallback_reason;
        if(result.fallback_reason==Swp00H8NoteOnFallbackReason::None)
            result.fallback_reason=Swp00H8NoteOnFallbackReason::AttenuationUnavailable;
        if(h8_pitch_correction_valid) {
            const auto started=renderer.note_on_with_h8_pitch(
                midi_channel,key,effective_velocity,sample_rate,h8_pitch_correction_cents);
            if(started!=0U) {
                result.started_voice_count=started;
                result.h8_pitch_correction_applied=true;
                result.ordinary_note_fallback=true;
                return started;
            }
            result.fallback_reason=Swp00H8NoteOnFallbackReason::RendererRejected;
        }
    }

    result.ordinary_note_fallback=true;
    result.started_voice_count=renderer.note_on(
        midi_channel,key,effective_velocity,sample_rate);
    return result.started_voice_count;
}

} // namespace qs300
