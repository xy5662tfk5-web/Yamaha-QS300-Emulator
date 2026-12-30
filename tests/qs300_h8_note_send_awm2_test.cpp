#include "qs300/reference_voice_bank.hpp"
#include "qs300/swp00_voice_blocks.hpp"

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

    // Exercise the actual per-channel AWM2 mixer registers, not only the
    // 16-byte adapter. Register 0x2A..0x2D must independently attenuate the
    // corresponding Reverb/Dry/Chorus/Variation buses before MEG processing.
    const auto make_channel=[](std::uint8_t reverb,std::uint8_t dry,
                               std::uint8_t chorus,std::uint8_t variation) {
        Swp00VoiceChannel channel;
        REQUIRE(channel.write_register(0x26U,0x00U));
        REQUIRE(channel.write_register(0x2EU,0x00U));
        REQUIRE(channel.write_register(0x2FU,0x00U));
        REQUIRE(channel.write_register(0x2AU,reverb));
        REQUIRE(channel.write_register(0x2BU,dry));
        REQUIRE(channel.write_register(0x2CU,chorus));
        REQUIRE(channel.write_register(0x2DU,variation));
        channel.key_on();
        return channel;
    };
    auto full=make_channel(0U,0U,0U,0U);
    const auto full_mod=full.advance_lfo();
    const auto full_bus=full.process_sample(16000,0U,full_mod);
    REQUIRE(full_bus.reverb>0);
    REQUIRE(full_bus.dry_left>0 && full_bus.dry_right>0);
    REQUIRE(full_bus.chorus_left>0 && full_bus.chorus_right>0);
    REQUIRE(full_bus.variation_left>0 && full_bus.variation_right>0);

    auto reverb_muted=make_channel(0xFFU,0U,0U,0U);
    const auto reverb_muted_mod=reverb_muted.advance_lfo();
    const auto reverb_muted_bus=reverb_muted.process_sample(16000,0U,reverb_muted_mod);
    REQUIRE(reverb_muted_bus.reverb<full_bus.reverb);
    REQUIRE(reverb_muted_bus.dry_left==full_bus.dry_left);
    REQUIRE(reverb_muted_bus.chorus_left==full_bus.chorus_left);
    REQUIRE(reverb_muted_bus.variation_left==full_bus.variation_left);

    auto dry_muted=make_channel(0U,0xFFU,0U,0U);
    const auto dry_muted_mod=dry_muted.advance_lfo();
    const auto dry_muted_bus=dry_muted.process_sample(16000,0U,dry_muted_mod);
    REQUIRE(dry_muted_bus.dry_left<full_bus.dry_left);
    REQUIRE(dry_muted_bus.dry_right<full_bus.dry_right);
    REQUIRE(dry_muted_bus.reverb==full_bus.reverb);

    auto chorus_muted=make_channel(0U,0U,0xFFU,0U);
    const auto chorus_muted_mod=chorus_muted.advance_lfo();
    const auto chorus_muted_bus=chorus_muted.process_sample(16000,0U,chorus_muted_mod);
    REQUIRE(chorus_muted_bus.chorus_left<full_bus.chorus_left);
    REQUIRE(chorus_muted_bus.reverb==full_bus.reverb);
    REQUIRE(chorus_muted_bus.variation_left==full_bus.variation_left);

    auto variation_muted=make_channel(0U,0U,0U,0xFFU);
    const auto variation_muted_mod=variation_muted.advance_lfo();
    const auto variation_muted_bus=variation_muted.process_sample(16000,0U,variation_muted_mod);
    REQUIRE(variation_muted_bus.variation_left<full_bus.variation_left);
    REQUIRE(variation_muted_bus.reverb==full_bus.reverb);
    REQUIRE(variation_muted_bus.chorus_left==full_bus.chorus_left);
    return EXIT_SUCCESS;
}
