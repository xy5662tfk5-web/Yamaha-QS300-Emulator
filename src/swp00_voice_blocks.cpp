#include "qs300/swp00_voice_blocks.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace qs300 {
namespace {
std::int64_t arithmetic_shift_right(std::int64_t value, unsigned bits) noexcept {
    if (bits == 0U) return value;
    const auto divisor = std::int64_t{1} << bits;
    return value >= 0 ? value / divisor : -(((-value) + divisor - 1) / divisor);
}
std::int32_t saturate_i32(std::int64_t value) noexcept {
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(
        value, std::numeric_limits<std::int32_t>::min(),
        std::numeric_limits<std::int32_t>::max()));
}
}

Swp00VoiceChannel::Swp00VoiceChannel() noexcept { clear(); }

void Swp00VoiceChannel::clear() noexcept {
    m_envelope.clear();
    m_filter.clear();
    m_lfo.clear();
    m_mixer.clear();
}

void Swp00VoiceChannel::key_on() noexcept {
    m_envelope.key_on();
    m_filter.key_on();
    // MAME's SWP00 LFO key_on is intentionally a no-op.
    m_mixer.key_on();
}

void Swp00VoiceChannel::trigger_release() noexcept { m_envelope.trigger_release(); }
bool Swp00VoiceChannel::active() const noexcept { return m_envelope.active(); }
std::uint16_t Swp00VoiceChannel::envelope_level() const noexcept {
    return static_cast<std::uint16_t>(std::clamp(m_envelope.level, 0, 0xFFF));
}

std::uint16_t Swp00VoiceChannel::interpolation_step(std::uint32_t speed,
                                                     std::uint32_t sample_counter) noexcept {
    if (speed >= 0x78U) return 0x1FU;
    std::uint32_t k0 = speed >> 3U;
    const std::uint32_t k1 = speed & 7U;
    if (speed >= 0x58U) {
        k0 -= 10U;
        const std::uint32_t a = (2U << k0) - 1U;
        const std::uint32_t b = (1U << k0) - 1U;
        constexpr std::array<std::uint8_t, 8> mask = {
            0x00, 0x80, 0x88, 0xA8, 0xAA, 0xEA, 0xEE, 0xFE
        };
        return static_cast<std::uint16_t>(
            ((static_cast<std::uint32_t>(mask[k1]) << (sample_counter & 7U)) & 0x80U) ? a : b);
    }

    k0 = 10U - k0;
    const std::uint32_t bitmask = (1U << k0) - 1U;
    if ((sample_counter & bitmask) != 0U) return 0;
    constexpr std::array<std::uint16_t, 8> mask = {
        0xAAAA, 0xEAAA, 0xEAEA, 0xEEEA, 0xEEEE, 0xFEEE, 0xFEFE, 0xFFFE
    };
    return ((static_cast<std::uint32_t>(mask[k1]) << ((sample_counter >> k0) & 0xFU)) & 0x8000U) ? 1U : 0U;
}

void Swp00VoiceChannel::Envelope::clear() noexcept {
    attack_speed = attack_level = decay_speed = decay_level = 0;
    level = 0xFFF;
    mode = EnvelopeMode::DecayDone;
}

void Swp00VoiceChannel::Envelope::key_on() noexcept {
    if ((decay_speed & 0x80U) != 0U) {
        level = 0;
        mode = EnvelopeMode::Decay;
    } else {
        level = (attack_speed & 0x80U) != 0U ? static_cast<std::int32_t>(attack_level) << 4U : 0;
        mode = EnvelopeMode::Attack;
    }
}

void Swp00VoiceChannel::Envelope::trigger_release() noexcept { mode = EnvelopeMode::Decay; }
bool Swp00VoiceChannel::Envelope::active() const noexcept {
    return mode != EnvelopeMode::DecayDone || level < 0x800;
}

std::uint16_t Swp00VoiceChannel::Envelope::step(std::uint32_t sample_counter) noexcept {
    const auto result = static_cast<std::uint16_t>(std::clamp(level, 0, 0xFFFF));
    switch (mode) {
    case EnvelopeMode::Attack:
        if ((attack_speed & 0x80U) != 0U) {
            auto next = level - Swp00VoiceChannel::interpolation_step(
                (attack_speed & 0x7FU) + (static_cast<std::uint32_t>(level >> 7U) << 2U), sample_counter);
            if (next <= 0) { next = 0; mode = EnvelopeMode::Decay; }
            level = next;
        } else {
            auto next = level + Swp00VoiceChannel::interpolation_step(attack_speed, sample_counter);
            if (attack_level != 0U) {
                const auto limit = static_cast<std::int32_t>(attack_level) << 4U;
                if (next >= limit) {
                    mode = EnvelopeMode::Decay;
                    if (next >= 0xFFF) next = 0xFFF;
                }
            } else if (next >= 0x800) {
                next = 0;
                mode = EnvelopeMode::Decay;
            }
            level = next;
        }
        break;
    case EnvelopeMode::Decay: {
        const std::uint32_t speed = decay_speed >= 0xE0U
            ? static_cast<std::uint32_t>(decay_speed - 0x90U) + (static_cast<std::uint32_t>(level >> 7U) << 2U)
            : static_cast<std::uint32_t>(decay_speed & 0x7FU);
        const auto limit = static_cast<std::int32_t>(decay_level) << 4U;
        if (level < limit) {
            level += Swp00VoiceChannel::interpolation_step(speed, sample_counter);
            if (level > limit) {
                mode = EnvelopeMode::DecayDone;
                if (level > 0xFFF) level = 0xFFF;
            }
        } else if (level > limit) {
            level -= Swp00VoiceChannel::interpolation_step(speed, sample_counter);
            if (level < limit) {
                mode = EnvelopeMode::DecayDone;
                if (level < 0) level = 0;
            }
        } else {
            mode = EnvelopeMode::DecayDone;
        }
        break;
    }
    case EnvelopeMode::DecayDone:
        break;
    }
    return result;
}

void Swp00VoiceChannel::Filter::clear() noexcept {
    info = 0x27FF; // MAME notes that the actual hardware reset value is unknown.
    speed = 0;
    sweep = FilterSweep::None;
    k_target = 0x7FF;
    k = 0xFFF;
    q = 0x80;
    band = low = 0;
}

void Swp00VoiceChannel::Filter::key_on() noexcept {
    band = low = 0;
    if ((speed & 0x80U) != 0U) {
        sweep = FilterSweep::Up;
        k = 0x800;
    } else {
        k = k_target;
        sweep = FilterSweep::None;
    }
}

void Swp00VoiceChannel::Filter::write_info(bool high, std::uint8_t value) noexcept {
    if (high) {
        info = static_cast<std::uint16_t>((static_cast<std::uint32_t>(info) & 0x00FFU) | (static_cast<std::uint32_t>(value) << 8U));
        const std::uint32_t q_value = (info >> 11U) + 4U;
        q = static_cast<std::int32_t>((0x10U - (q_value & 7U)) << (4U - (q_value >> 3U)));
    } else {
        info = static_cast<std::uint16_t>((info & 0xFF00U) | value);
    }
    k_target = static_cast<std::uint16_t>(info & 0x07FFU);
    if (k_target != 0U) k_target = static_cast<std::uint16_t>(k_target | 0x0800U);
}

std::int32_t Swp00VoiceChannel::Filter::step(std::int16_t input, std::int32_t lfo_mod,
                                            std::uint32_t sample_counter) noexcept {
    const auto km = std::max<std::int32_t>(static_cast<std::int32_t>(k) - lfo_mod, 0);
    const std::int64_t coefficient = static_cast<std::int64_t>(0x101 + (km & 0xFF)) << (static_cast<unsigned>(km) >> 8U);
    const auto h = static_cast<std::int64_t>(input) * 64 - low - arithmetic_shift_right(static_cast<std::int64_t>(q) * band, 7U);
    band = saturate_i32(static_cast<std::int64_t>(band) + arithmetic_shift_right(coefficient * h, 24U));
    low = saturate_i32(static_cast<std::int64_t>(low) + arithmetic_shift_right(coefficient * band, 24U));

    switch (sweep) {
    case FilterSweep::None:
        if (k < k_target) {
            k = static_cast<std::uint16_t>(std::min<std::uint32_t>(k_target,
                static_cast<std::uint32_t>(k) + Swp00VoiceChannel::interpolation_step(speed & 0x7FU, sample_counter)));
        } else if (k > k_target) {
            const auto step_value = Swp00VoiceChannel::interpolation_step(speed & 0x7FU, sample_counter);
            k = static_cast<std::uint16_t>(k > step_value ? std::max<std::uint32_t>(k_target, k - step_value) : k_target);
        }
        break;
    case FilterSweep::Up:
        k = static_cast<std::uint16_t>(std::min<std::uint32_t>(0xFFFFU,
            static_cast<std::uint32_t>(k) + Swp00VoiceChannel::interpolation_step(speed & 0x7FU, sample_counter)));
        if (k >= 0xFFFU) { k = k_target; sweep = FilterSweep::Done; }
        break;
    case FilterSweep::Done:
        break;
    }
    return low;
}

void Swp00VoiceChannel::Lfo::clear() noexcept {
    counter = 0;
    amplitude_level = 0;
    pitch_level = 0;
    speed = 0x80;
}

Swp00Modulation Swp00VoiceChannel::Lfo::step() noexcept {
    const std::uint32_t exponent = (speed >> 3U) & 7U;
    const std::uint32_t step_value = exponent < 7U
        ? (8U | (speed & 7U)) << exponent
        : (8U + 2U * (speed & 7U)) << 7U;
    counter = (counter + step_value) & 0x3FFFFFU;
    Swp00Modulation result{};
    if ((speed & 0x80U) == 0U) {
        std::int32_t shaped = static_cast<std::int32_t>(counter);
        if ((speed & 0x40U) != 0U) {
            shaped = static_cast<std::int32_t>(((counter << 1U) & 0x3FFFFFU) ^
                ((counter & 0x200000U) != 0U ? 0x3FFFFFU : 0U));
        }
        result.amplitude = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(shaped)) * (amplitude_level & 0x1FU)) >> 16U);
        result.frequency = saturate_i32(arithmetic_shift_right(
            static_cast<std::int64_t>(shaped - 0x200000) * pitch_level, 21U));
        result.filter = static_cast<std::int32_t>(
            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(shaped)) * (amplitude_level & 0xE0U)) >> 20U);
    }
    return result;
}

void Swp00VoiceChannel::Mixer::clear() noexcept {
    current_global = current_pan_left = current_pan_right = 0xFFF;
    target_global = target_pan_left = target_pan_right = 0xFFF;
    global = pan = dry = reverb = chorus = variation = 0xFF;
}

void Swp00VoiceChannel::Mixer::key_on() noexcept {
    current_global = target_global;
    current_pan_left = target_pan_left;
    current_pan_right = target_pan_right;
}

std::int32_t Swp00VoiceChannel::Mixer::volume_apply(std::int32_t level,
                                                    std::int32_t sample) noexcept {
    if (level >= 0xFFF) return 0;
    if (level < 0) level = 0;
    const std::int32_t exponent = level >> 8;
    const std::int32_t mantissa = level & 0xFF;
    const std::int64_t multiplier = (0x1000000LL - (static_cast<std::int64_t>(mantissa) << 15U)) >> exponent;
    return saturate_i32(arithmetic_shift_right(static_cast<std::int64_t>(sample) * multiplier, 24U));
}

Swp00ChannelBus Swp00VoiceChannel::Mixer::step(std::int32_t sample, std::uint16_t envelope,
                                               std::uint32_t tremolo) noexcept {
    Swp00ChannelBus out{};
    const auto base = static_cast<std::int32_t>(envelope) + static_cast<std::int32_t>(tremolo) + current_global;
    out.dry_left = volume_apply(base + (static_cast<std::int32_t>(dry) << 4U) + current_pan_left, sample);
    out.dry_right = volume_apply(base + (static_cast<std::int32_t>(dry) << 4U) + current_pan_right, sample);
    out.reverb = volume_apply(base + (static_cast<std::int32_t>(reverb) << 4U), sample);
    out.chorus_left = volume_apply(base + (static_cast<std::int32_t>(chorus) << 4U) + current_pan_left, sample);
    out.chorus_right = volume_apply(base + (static_cast<std::int32_t>(chorus) << 4U) + current_pan_right, sample);
    out.variation_left = volume_apply(base + (static_cast<std::int32_t>(variation) << 4U) + current_pan_left, sample);
    out.variation_right = volume_apply(base + (static_cast<std::int32_t>(variation) << 4U) + current_pan_right, sample);

    auto ramp = [](std::uint16_t current, std::uint16_t target) noexcept {
        if (current < target) return static_cast<std::uint16_t>(current + 1U);
        if (current > target) return static_cast<std::uint16_t>(current - 1U);
        return current;
    };
    current_global = ramp(current_global, target_global);
    current_pan_left = ramp(current_pan_left, target_pan_left);
    current_pan_right = ramp(current_pan_right, target_pan_right);
    return out;
}

bool Swp00VoiceChannel::write_register(std::uint8_t reg, std::uint8_t value) noexcept {
    switch (reg) {
    case 0x20: m_filter.write_info(true, value); break;
    case 0x21: m_filter.write_info(false, value); break;
    case 0x22: m_filter.speed = value; break;
    case 0x23: m_lfo.amplitude_level = value; break;
    case 0x24: m_lfo.speed = value; break;
    case 0x25: m_lfo.pitch_level = value; break;
    case 0x26: m_envelope.attack_speed = value; break;
    case 0x27: m_envelope.attack_level = value; break;
    case 0x28:
        m_envelope.decay_speed = value;
        if ((value & 0x80U) != 0U) m_envelope.mode = EnvelopeMode::Decay;
        break;
    case 0x29: m_envelope.decay_level = value; break;
    case 0x2A: m_mixer.reverb = value; break;
    case 0x2B: m_mixer.dry = value; break;
    case 0x2C: m_mixer.chorus = value; break;
    case 0x2D: m_mixer.variation = value; break;
    case 0x2E:
        m_mixer.global = value;
        m_mixer.target_global = static_cast<std::uint16_t>(static_cast<std::uint32_t>(value) << 4U);
        break;
    case 0x2F:
        m_mixer.pan = value;
        m_mixer.target_pan_left = static_cast<std::uint16_t>((static_cast<std::uint32_t>(value) << 2U) & 0x03C0U);
        m_mixer.target_pan_right = static_cast<std::uint16_t>((static_cast<std::uint32_t>(value) << 6U) & 0x03C0U);
        if (m_mixer.target_pan_left == 0x03C0U) m_mixer.target_pan_left = 0x0FFFU;
        if (m_mixer.target_pan_right == 0x03C0U) m_mixer.target_pan_right = 0x0FFFU;
        break;
    default: return false;
    }
    return true;
}

Swp00Modulation Swp00VoiceChannel::advance_lfo() noexcept { return m_lfo.step(); }

Swp00ChannelBus Swp00VoiceChannel::process_sample(std::int16_t sample,
                                                   std::uint32_t sample_counter,
                                                   const Swp00Modulation& modulation) noexcept {
    if (!m_envelope.active()) return {};
    const auto filtered = m_filter.step(sample, modulation.filter, sample_counter);
    const auto envelope = m_envelope.step(sample_counter);
    return m_mixer.step(filtered, envelope, modulation.amplitude);
}

} // namespace qs300
