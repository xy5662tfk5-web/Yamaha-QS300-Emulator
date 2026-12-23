#pragma once
#include "qs300/swp00_sample_stream.hpp"
#include "qs300/swp00_voice_blocks.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
namespace qs300 {
struct Swp00VoiceRuntimeResult {
    Swp00ChannelBus buses{};
    Swp00StreamFault fault{Swp00StreamFault::None};
    bool active{};
    bool stream_ended{};
    explicit operator bool() const noexcept { return fault == Swp00StreamFault::None; }
};
class Swp00VoiceRuntime final {
public:
    Swp00VoiceRuntime() noexcept = default;
    void configure(const Swp00StreamConfig&, const std::array<std::uint8_t,16>&) noexcept;
    void set_pitch(std::uint16_t pitch) noexcept;
    void clear() noexcept;
    void key_on() noexcept;
    void trigger_release(std::uint8_t release_speed = 0xE0U) noexcept;
    bool write_register(std::uint8_t reg, std::uint8_t value) noexcept;
    bool active() const noexcept;
    Swp00VoiceRuntimeResult next(const std::uint8_t*,std::size_t,std::uint32_t) noexcept;
private:
    Swp00SampleStream m_stream;
    Swp00VoiceChannel m_channel;
    bool m_stream_faulted{};
};
} // namespace qs300
