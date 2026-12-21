#include "qs300/swp00_device_core.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
namespace qs300 {
namespace {
std::int32_t saturate(std::int64_t v) noexcept {
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(v,std::numeric_limits<std::int32_t>::min(),std::numeric_limits<std::int32_t>::max()));
}
}
bool Swp00DeviceCore::configure_channel(std::size_t c,const Swp00StreamConfig& s,const std::array<std::uint8_t,16>& r) noexcept {
    if(c>=m_channels.size()) return false;
    m_channels[c].configure(s,r); m_configured[c]=true; return true;
}
bool Swp00DeviceCore::key_on(std::size_t c) noexcept {
    if(c>=m_channels.size()||!m_configured[c]) return false;
    m_channels[c].key_on(); return true;
}
bool Swp00DeviceCore::trigger_release(std::size_t c) noexcept {
    if(c>=m_channels.size()||!m_configured[c]) return false;
    m_channels[c].trigger_release(); return true;
}
bool Swp00DeviceCore::channel_active(std::size_t c) const noexcept {
    return c<m_channels.size()&&m_configured[c]&&m_channels[c].active();
}
Swp00DeviceMix Swp00DeviceCore::render_sample(const std::uint8_t* wave,std::size_t size,std::uint32_t counter) noexcept {
    std::int64_t dl=0,dr=0,rv=0,cl=0,cr=0,vl=0,vr=0;
    Swp00DeviceMix out{};
    for(std::size_t i=0;i<m_channels.size();++i) {
        if(!m_configured[i]||!m_channels[i].active()) continue;
        const auto v=m_channels[i].next(wave,size,counter);
        if(!v) { out.fault_channels|=(std::uint32_t{1}<<static_cast<unsigned>(i)); continue; }
        if(v.active) out.active_channels|=(std::uint32_t{1}<<static_cast<unsigned>(i));
        dl+=v.buses.dry_left; dr+=v.buses.dry_right; rv+=v.buses.reverb;
        cl+=v.buses.chorus_left; cr+=v.buses.chorus_right;
        vl+=v.buses.variation_left; vr+=v.buses.variation_right;
    }
    out.buses.dry_left=saturate(dl); out.buses.dry_right=saturate(dr); out.buses.reverb=saturate(rv);
    out.buses.chorus_left=saturate(cl); out.buses.chorus_right=saturate(cr);
    out.buses.variation_left=saturate(vl); out.buses.variation_right=saturate(vr);
    return out;
}
} // namespace qs300
