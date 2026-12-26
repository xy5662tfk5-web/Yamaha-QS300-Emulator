#include "qs300/reference_voice_bank.hpp"

#include <array>
#include <cstdlib>
#include <cstdio>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 H8 note-send AWM2 register test failed at line %d\\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(x) require_at((x),__LINE__)
}

int main() {
    using namespace qs300;
    std::array<std::uint8_t,16> base{};
    for(std::size_t i=0;i<base.size();++i)
        base[i]=static_cast<std::uint8_t>(i);

    Swp00H8EffectSendOutput sends{};
    sends.dry_attenuation=0x31U;
    sends.reverb_attenuation=0x42U;
    sends.chorus_attenuation=0x53U;
    sends.variation_attenuation=0x64U;

    const auto actual=ReferenceVoiceRenderer::with_note_effect_sends(base,sends);
    REQUIRE(actual[10U]==0x42U);
    REQUIRE(actual[11U]==0x31U);
    REQUIRE(actual[12U]==0x53U);
    REQUIRE(actual[13U]==0x64U);
    for(std::size_t i=0;i<actual.size();++i) {
        if(i<10U || i>13U)
            REQUIRE(actual[i]==base[i]);
    }

    // Zero and maximum attenuation values are passed through literally; the
    // H8 calculator owns scaling and this adapter performs no second transform.
    sends.dry_attenuation=0x00U;
    sends.reverb_attenuation=0xFFU;
    sends.chorus_attenuation=0x00U;
    sends.variation_attenuation=0xFFU;
    const auto extremes=ReferenceVoiceRenderer::with_note_effect_sends(base,sends);
    REQUIRE(extremes[10U]==0xFFU && extremes[11U]==0x00U);
    REQUIRE(extremes[12U]==0x00U && extremes[13U]==0xFFU);
    return EXIT_SUCCESS;
}
