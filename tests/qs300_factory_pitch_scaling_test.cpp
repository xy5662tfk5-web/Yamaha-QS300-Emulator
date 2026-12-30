#include "qs300/factory_voice_playback_resolver.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>

int main() {
    qs300::FactoryVoiceElementPlan plan{};
    plan.descriptor.raw[1] = 60U;   // sample root key
    plan.descriptor.raw[2] = 5U;    // signed sample fine tune
    plan.element.detune_cents = -3;
    plan.element.pitch_scaling_center = 64U;

    constexpr std::array<std::int32_t, 6> expected_above_center{
        1202, 802, 562, 482, 442, 402
    };
    constexpr std::array<std::int32_t, 6> expected_below_center{
        -398, 2, 242, 322, 362, 402
    };

    for (std::uint8_t rate = 0U; rate < 6U; ++rate) {
        plan.element.pitch_scaling_rate = rate;
        if (plan.pitch_cents_from_sample_root(72U) != expected_above_center[rate] ||
            plan.pitch_cents_from_sample_root(56U) != expected_below_center[rate] ||
            plan.pitch_cents_from_sample_root(64U) != 402)
            return EXIT_FAILURE;
    }

    // At 100% tracking, Center Note must not alter normal sample-root tuning.
    plan.element.pitch_scaling_rate = 0U;
    plan.element.pitch_scaling_center = 0U;
    if (plan.pitch_cents_from_sample_root(72U) != 1202)
        return EXIT_FAILURE;

    // At 0% tracking, every key has the pitch of the Center Note.
    plan.element.pitch_scaling_rate = 5U;
    plan.element.pitch_scaling_center = 72U;
    if (plan.pitch_cents_from_sample_root(0U) != 1202 ||
        plan.pitch_cents_from_sample_root(127U) != 1202)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
