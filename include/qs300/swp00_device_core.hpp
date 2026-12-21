#pragma once
#include "qs300/swp00_voice_runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
namespace qs300 {
constexpr std::size_t kSwp00ChannelCount=32;
struct Swp00DeviceMix {
    Swp00ChannelBus buses{};
    std::uint32_t active_channels{};
    std::uint32_t fault_channels{};
};
class Swp00DeviceCore final {
public:
    bool configure_channel(std::size_t,const Swp00StreamConfig&,const std::array<std::uint8_t,16>&) noexcept;
    bool key_on(std::size_t) noexcept;
    bool trigger_release(std::size_t) noexcept;
    bool channel_active(std::size_t) const noexcept;
    Swp00DeviceMix render_sample(const std::uint8_t*,std::size_t,std::uint32_t) noexcept;
private:
    std::array<Swp00VoiceRuntime,kSwp00ChannelCount> m_channels{};
    std::array<bool,kSwp00ChannelCount> m_configured{};
};
} // namespace qs300
