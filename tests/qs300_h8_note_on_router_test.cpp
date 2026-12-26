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

    return EXIT_SUCCESS;
}
