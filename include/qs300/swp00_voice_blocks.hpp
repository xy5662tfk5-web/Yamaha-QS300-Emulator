#pragma once

#include <cstdint>

namespace qs300 {

struct Swp00Modulation {
    std::uint32_t amplitude{};
    std::int32_t frequency{};
    std::int32_t filter{};
};

struct Swp00ChannelBus {
    std::int32_t dry_left{};
    std::int32_t dry_right{};
    std::int32_t reverb{};
    std::int32_t chorus_left{};
    std::int32_t chorus_right{};
    std::int32_t variation_left{};
    std::int32_t variation_right{};
};

// Host-independent implementation of the SWP00 per-channel AWM2 blocks:
// envelope, low-pass filter, LFO and dry/effect-send mixer. The sample
// streaming block is supplied by Swp00SampleStream; MEG is intentionally
// outside this class.
class Swp00VoiceChannel final {
public:
    Swp00VoiceChannel() noexcept;

    void clear() noexcept;
    void key_on() noexcept;
    void trigger_release(std::uint8_t release_speed = 0xE0U) noexcept;
    bool active() const noexcept;

    // SWP00 AWM2 channel registers 0x20..0x2f.
    bool write_register(std::uint8_t reg, std::uint8_t value) noexcept;

    // Call once per output sample before checking active(), matching the
    // SWP00 stream update order. Returned frequency modulation is passed
    // into Swp00SampleStream::next(); filter modulation is used below.
    Swp00Modulation advance_lfo() noexcept;

    // Process one already-decoded streaming-block sample with the modulation
    // returned by advance_lfo() for the same output sample.
    Swp00ChannelBus process_sample(std::int16_t sample,
                                   std::uint32_t sample_counter,
                                   const Swp00Modulation& modulation) noexcept;

    std::uint16_t envelope_level() const noexcept;

    static std::uint16_t interpolation_step(std::uint32_t speed,
                                            std::uint32_t sample_counter) noexcept;

private:
    enum class EnvelopeMode : std::uint8_t { Attack = 0, Decay = 2, DecayDone = 3 };
    enum class FilterSweep : std::uint8_t { None = 0, Up = 1, Done = 2 };

    struct Envelope {
        std::uint8_t attack_speed{};
        std::uint8_t attack_level{};
        std::uint8_t decay_speed{};
        std::uint8_t decay_level{};
        std::int32_t level{0xFFF};
        EnvelopeMode mode{EnvelopeMode::DecayDone};

        void clear() noexcept;
        void key_on() noexcept;
        void trigger_release(std::uint8_t release_speed) noexcept;
        bool active() const noexcept;
        std::uint16_t step(std::uint32_t sample_counter) noexcept;
    };

    struct Filter {
        std::int32_t q{0x80};
        std::int32_t band{};
        std::int32_t low{};
        std::uint16_t k{0xFFF};
        std::uint16_t k_target{0x7FF};
        std::uint16_t info{0x27FF};
        std::uint8_t speed{};
        FilterSweep sweep{FilterSweep::None};

        void clear() noexcept;
        void key_on() noexcept;
        void write_info(bool high, std::uint8_t value) noexcept;
        std::int32_t step(std::int16_t input, std::int32_t lfo_mod,
                          std::uint32_t sample_counter) noexcept;
    };

    struct Lfo {
        std::uint32_t counter{};
        std::uint8_t speed{0x80};
        std::uint8_t amplitude_level{};
        std::uint8_t pitch_level{};

        void clear() noexcept;
        Swp00Modulation step() noexcept;
    };

    struct Mixer {
        std::uint16_t current_global{0xFFF};
        std::uint16_t current_pan_left{0xFFF};
        std::uint16_t current_pan_right{0xFFF};
        std::uint16_t target_global{0xFFF};
        std::uint16_t target_pan_left{0xFFF};
        std::uint16_t target_pan_right{0xFFF};
        std::uint8_t global{0xFF};
        std::uint8_t pan{0xFF};
        std::uint8_t dry{0xFF};
        std::uint8_t reverb{0xFF};
        std::uint8_t chorus{0xFF};
        std::uint8_t variation{0xFF};

        void clear() noexcept;
        void key_on() noexcept;
        Swp00ChannelBus step(std::int32_t sample, std::uint16_t envelope,
                             std::uint32_t tremolo) noexcept;
        static std::int32_t volume_apply(std::int32_t level,
                                         std::int32_t sample) noexcept;
    };

    Envelope m_envelope;
    Filter m_filter;
    Lfo m_lfo;
    Mixer m_mixer;
};

} // namespace qs300
