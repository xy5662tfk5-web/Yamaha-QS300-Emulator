#include "qs300/swp00_h8_note_on_router.hpp"

#include <cstdlib>
#include <cstdio>
#include <string>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 H8 note-on router test failed at line %d\\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(x) require_at((x),__LINE__)
}

int main() {
    using namespace qs300;
    Swp00H8NoteOnRouter router;
    ReferenceVoiceRenderer renderer;
    Swp00H8EffectRuntime runtime;
    Swp00H8NoteEffectPipelineInput input{};
    Swp00H8NoteOnRouteResult result{};
    std::string error;

    // Ordinary JUCE MIDI has no H8 routing-tag/PartState event context.
    // The router must keep the ordinary voice path and never invent one.
    REQUIRE(router.note_on(renderer,nullptr,nullptr,0U,60U,100U,44100.0,
                           result,error)==0U);
    REQUIRE(result.ordinary_note_fallback);
    REQUIRE(!result.pipeline_attempted && !result.h8_effects_applied);
    REQUIRE(result.fallback_reason==Swp00H8NoteOnFallbackReason::NoEventContext);

    // A supplied event context is still insufficient until the exact 32-slot
    // PartState snapshot has been imported into a firmware-validated runtime.
    REQUIRE(router.note_on(renderer,&runtime,&input,0U,60U,100U,44100.0,
                           result,error)==0U);
    REQUIRE(result.ordinary_note_fallback);
    REQUIRE(!result.pipeline_attempted && !result.h8_effects_applied);
    REQUIRE(result.fallback_reason==Swp00H8NoteOnFallbackReason::RuntimeUnavailable);

    // The audio-thread entry point consumes precomputed values only. A valid
    // H8 result reaches the renderer; this empty renderer then forces a clean
    // RendererRejected fallback without touching strings or the H8 pipeline.
    Swp00H8EffectSendOutput sends{};
    sends.dry_attenuation=0x22U;
    sends.reverb_attenuation=0x33U;
    sends.chorus_attenuation=0x44U;
    sends.variation_attenuation=0x55U;
    REQUIRE(router.note_on_precalculated(
        renderer,true,true,true,&sends,Swp00H8NoteOnFallbackReason::None,
        0U,60U,100U,44100.0,result,0,false,73U,true)==0U);
    REQUIRE(result.pipeline_attempted && result.note_record_found);
    REQUIRE(result.attenuation_values_valid && !result.h8_effects_applied);
    REQUIRE(result.h8_velocity_adjustment_applied);
    REQUIRE(result.h8_adjusted_velocity==73U);
    REQUIRE(result.ordinary_note_fallback);
    REQUIRE(result.fallback_reason==Swp00H8NoteOnFallbackReason::RendererRejected);

    // A matching note-record lookup is not enough to reapply PartState
    // velocity scaling: the capture must explicitly be marked as pre-0x06468.
    REQUIRE(router.note_on_precalculated(
        renderer,true,true,false,nullptr,
        Swp00H8NoteOnFallbackReason::AttenuationUnavailable,
        0U,60U,100U,44100.0,result,0,false,61U,false)==0U);
    REQUIRE(result.note_record_found && !result.h8_velocity_adjustment_applied);
    REQUIRE(result.h8_adjusted_velocity==100U);
    REQUIRE(result.ordinary_note_fallback);

    // A captured H8 Part Detune correction can be forwarded independently
    // of the effect-send branch; this empty renderer rejects either voice path.
    REQUIRE(router.note_on_precalculated(
        renderer,true,true,false,nullptr,
        Swp00H8NoteOnFallbackReason::AttenuationUnavailable,
        0U,60U,100U,44100.0,result,49,true,61U,true)==0U);
    REQUIRE(result.ordinary_note_fallback);
    REQUIRE(!result.h8_effects_applied && !result.h8_pitch_correction_applied);
    REQUIRE(result.h8_velocity_adjustment_applied);
    REQUIRE(result.h8_adjusted_velocity==61U);
    REQUIRE(result.fallback_reason==Swp00H8NoteOnFallbackReason::RendererRejected);

    // A producer-side pipeline failure is carried into the audio callback as
    // a small enum; ordinary MIDI still sounds via the regular note path.
    REQUIRE(router.note_on_precalculated(
        renderer,true,false,false,nullptr,
        Swp00H8NoteOnFallbackReason::PipelineRejected,
        0U,60U,100U,44100.0,result)==0U);
    REQUIRE(result.pipeline_attempted && !result.note_record_found);
    REQUIRE(!result.attenuation_values_valid && result.ordinary_note_fallback);
    REQUIRE(!result.h8_velocity_adjustment_applied);
    REQUIRE(result.h8_adjusted_velocity==100U);
    REQUIRE(result.fallback_reason==Swp00H8NoteOnFallbackReason::PipelineRejected);

    return EXIT_SUCCESS;
}
