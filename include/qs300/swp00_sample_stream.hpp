#pragma once

#include <cstddef>
#include <cstdint>

namespace qs300 {

// SWP00 sample formats used by the QS300 reference catalog.
enum class Swp00SampleFormat : std::uint8_t {
    Pcm16 = 0x00,
    Pcm12 = 0x40,
    Pcm8 = 0x80,
    Compressed8 = 0xC0
};

struct Swp00StreamConfig {
    // SWP00's address register points at the loop anchor. The start register
    // counts samples before that anchor, so playback begins at a negative
    // relative sample position (matching MAME's SWP00 implementation).
    std::uint32_t loop_anchor_address{};
    std::uint16_t samples_before_loop{};
    std::uint16_t loop_samples{}; // zero means one-shot playback
    std::uint16_t initial_phase{0x8000};
    std::uint16_t pitch{};
    std::uint8_t format{static_cast<std::uint8_t>(Swp00SampleFormat::Pcm8)};
};

enum class Swp00StreamFault {
    None,
    MissingWaveRom,
    AddressOutOfRange,
    InvalidFormat,
    CompressedStreamRunaway
};

struct Swp00StreamResult {
    std::int16_t sample{};
    bool ended{}; // true only on the sample that transitions to done
    Swp00StreamFault fault{Swp00StreamFault::None};

    explicit operator bool() const noexcept { return fault == Swp00StreamFault::None; }
};

// Host-independent SWP00 streaming-block sample reader.
//
// The data unpacking, DPCM delta expansion, pitch accumulator and 2-point
// interpolation follow MAME's BSD-3-Clause SWP00 reference implementation.
// This class deliberately does not emulate envelopes, filters, channel
// allocation, register bus timing, MEG effects or the QS300 H8 voice setup.
class Swp00SampleStream final {
public:
    explicit Swp00SampleStream(Swp00StreamConfig config = {}) noexcept;

    void configure(Swp00StreamConfig config) noexcept;
    void set_pitch(std::uint16_t pitch) noexcept { m_config.pitch = pitch; }
    void reset() noexcept;
    void key_on() noexcept;

    Swp00StreamResult next(const std::uint8_t* wave_rom,
                           std::size_t wave_rom_size,
                           std::int32_t frequency_mod = 0) noexcept;

    bool done() const noexcept { return m_done; }
    std::int32_t sample_position() const noexcept { return m_position; }
    std::uint32_t fractional_position() const noexcept { return m_position_fraction; }

private:
    bool read_byte(const std::uint8_t* wave, std::size_t size,
                   std::int64_t relative, std::uint8_t& value) const noexcept;
    bool read_word(const std::uint8_t* wave, std::size_t size,
                   std::int64_t relative, std::uint16_t& value) const noexcept;
    bool decode_16(const std::uint8_t*, std::size_t, std::int16_t&, std::int16_t&) const noexcept;
    bool decode_12(const std::uint8_t*, std::size_t, std::int16_t&, std::int16_t&) const noexcept;
    bool decode_8(const std::uint8_t*, std::size_t, std::int16_t&, std::int16_t&) const noexcept;
    bool decode_compressed8(const std::uint8_t*, std::size_t,
                            std::int16_t&, std::int16_t&, Swp00StreamFault&) noexcept;
    void dpcm_step(std::uint8_t input) noexcept;
    std::uint32_t pitch_step() const noexcept;

    Swp00StreamConfig m_config{};
    std::int32_t m_position{};
    std::uint32_t m_position_fraction{};
    std::int16_t m_dpcm_sample0{};
    std::int16_t m_dpcm_sample1{};
    std::int64_t m_dpcm_position{};
    std::int32_t m_dpcm_delta{};
    bool m_done{};
    std::int16_t m_last_sample{};
};

} // namespace qs300
