#include "qs300/swp00_sample_stream.hpp"

// Independent host-side port of the SWP00 sample-streaming block behavior
// documented by MAME. MAME reference: BSD-3-Clause, Olivier Galibert.
#include <array>
#include <cstring>
#include <limits>

namespace qs300 {
namespace {
std::int64_t asr(std::int64_t v, unsigned n) noexcept {
    if (!n) return v;
    const auto d = std::int64_t{1} << n;
    return v >= 0 ? v / d : -(((-v) + d - 1) / d);
}
std::int16_t s16(std::uint16_t v) noexcept {
    std::int16_t out{};
    std::memcpy(&out, &v, sizeof(out));
    return out;
}
std::int32_t floor4(std::int32_t v) noexcept {
    return static_cast<std::int32_t>(asr(v, 2));
}
const std::array<std::int16_t, 256>& dpcm_table() noexcept {
    static const auto t = [] {
        std::array<std::int16_t, 256> a{};
        constexpr std::int16_t off[4] = {0, 0x20, 0x60, 0xE0};
        for (std::uint32_t i = 0; i < 128; ++i) {
            const auto e = i >> 5;
            const auto b = static_cast<std::int16_t>(((i & 31U) << e) + static_cast<std::uint32_t>(off[e]));
            a[i] = b;
            a[i + 128] = static_cast<std::int16_t>(-b);
        }
        a[0x80] = 0x88;
        return a;
    }();
    return t;
}
constexpr std::array<std::int32_t, 8> kDpcmLimit = {
    0x7FFF, 0x7FFE, 0x7FFC, 0x7FF8, 0x7FF0, 0x7FE0, 0x7FC0, 0x7F80
};
}

Swp00SampleStream::Swp00SampleStream(Swp00StreamConfig c) noexcept : m_config(c) { reset(); }
void Swp00SampleStream::configure(Swp00StreamConfig c) noexcept { m_config = c; reset(); }
void Swp00SampleStream::reset() noexcept {
    m_position = 0; m_position_fraction = 0; m_dpcm_sample0 = 0; m_dpcm_sample1 = 0;
    m_dpcm_position = 0; m_dpcm_delta = 0; m_done = false; m_last_sample = 0;
}
void Swp00SampleStream::key_on() noexcept {
    m_position = -static_cast<std::int32_t>(m_config.samples_before_loop);
    m_position_fraction = (static_cast<std::uint32_t>(m_config.initial_phase) << 1U) & 0x7FFEU;
    m_dpcm_sample0 = 0; m_dpcm_sample1 = 0;
    m_dpcm_position = static_cast<std::int64_t>(m_position) + 1;
    m_dpcm_delta = 0; m_done = false; m_last_sample = 0;
}

bool Swp00SampleStream::read_byte(const std::uint8_t* w, std::size_t n, std::int64_t rel,
                                  std::uint8_t& out) const noexcept {
    const auto a = static_cast<std::int64_t>(m_config.loop_anchor_address) + rel;
    if (!w || a < 0 || static_cast<std::uint64_t>(a) >= n) return false;
    out = w[static_cast<std::size_t>(a)];
    return true;
}
bool Swp00SampleStream::read_word(const std::uint8_t* w, std::size_t n, std::int64_t rel,
                                  std::uint16_t& out) const noexcept {
    std::uint8_t lo{}, hi{};
    if (!read_byte(w, n, rel, lo) || !read_byte(w, n, rel + 1, hi)) return false;
    out = static_cast<std::uint16_t>(lo | (static_cast<std::uint16_t>(hi) << 8U));
    return true;
}
bool Swp00SampleStream::decode_16(const std::uint8_t* w, std::size_t n,
                                  std::int16_t& a, std::int16_t& b) const noexcept {
    const auto p = static_cast<std::int64_t>(m_position) * 2;
    std::uint16_t x{}, y{};
    if (!read_word(w,n,p,x) || !read_word(w,n,p+2,y)) return false;
    a=s16(x); b=s16(y); return true;
}
bool Swp00SampleStream::decode_12(const std::uint8_t* w, std::size_t n,
                                  std::int16_t& a, std::int16_t& b) const noexcept {
    const auto p = static_cast<std::int64_t>(floor4(m_position)) * 6;
    std::uint16_t x{},y{},z{},q{};
    switch (m_position & 3) {
    case 0:
        if (!read_word(w,n,p,x) || !read_word(w,n,p+2,y)) return false;
        a=s16(static_cast<std::uint16_t>(static_cast<std::uint32_t>(x)<<4U));
        b=s16(static_cast<std::uint16_t>(((static_cast<std::uint32_t>(x)>>8U)|(static_cast<std::uint32_t>(y)<<8U))&0xFFF0U)); break;
    case 1:
        if (!read_word(w,n,p,x)||!read_word(w,n,p+2,y)||!read_word(w,n,p+4,z)) return false;
        a=s16(static_cast<std::uint16_t>(((static_cast<std::uint32_t>(x)>>8U)|(static_cast<std::uint32_t>(y)<<8U))&0xFFF0U));
        b=s16(static_cast<std::uint16_t>(((static_cast<std::uint32_t>(y)>>4U)&0x0FF0U)|(static_cast<std::uint32_t>(z)<<12U))); break;
    case 2:
        if (!read_word(w,n,p+2,y)||!read_word(w,n,p+4,z)) return false;
        a=s16(static_cast<std::uint16_t>(((static_cast<std::uint32_t>(y)>>4U)&0x0FF0U)|(static_cast<std::uint32_t>(z)<<12U)));
        b=s16(static_cast<std::uint16_t>(z&0xFFF0U)); break;
    case 3:
        if (!read_word(w,n,p+4,z)||!read_word(w,n,p+6,q)) return false;
        a=s16(static_cast<std::uint16_t>(z&0xFFF0U)); b=s16(static_cast<std::uint16_t>(static_cast<std::uint32_t>(q)<<4U)); break;
    default: return false;
    }
    return true;
}
bool Swp00SampleStream::decode_8(const std::uint8_t* w, std::size_t n,
                                 std::int16_t& a, std::int16_t& b) const noexcept {
    std::uint8_t x{},y{};
    if (!read_byte(w,n,m_position,x)||!read_byte(w,n,static_cast<std::int64_t>(m_position)+1,y)) return false;
    a=s16(static_cast<std::uint16_t>(static_cast<std::uint32_t>(x)<<8U)); b=s16(static_cast<std::uint16_t>(static_cast<std::uint32_t>(y)<<8U)); return true;
}
void Swp00SampleStream::dpcm_step(std::uint8_t in) noexcept {
    const auto mode=m_config.format&3U, scale=(m_config.format>>2U)&7U;
    m_dpcm_sample0=m_dpcm_sample1;
    auto delta=m_dpcm_delta+dpcm_table()[in];
    auto sample=static_cast<std::int32_t>(m_dpcm_sample1)+delta*static_cast<std::int32_t>(1U<<scale);
    if (sample < -0x8000) { sample=-0x8000; delta=0; }
    else if (sample > kDpcmLimit[scale]) { sample=kDpcmLimit[scale]; delta=0; }
    m_dpcm_sample1=static_cast<std::int16_t>(sample);
    switch(mode) { case 0: delta=delta*7/8; break; case 1: delta=delta*3/4; break; case 2: delta/=2; break; default: delta=0; break; }
    m_dpcm_delta=delta;
}
bool Swp00SampleStream::decode_compressed8(const std::uint8_t* w,std::size_t n,
    std::int16_t& a,std::int16_t& b,Swp00StreamFault& fault) noexcept {
    const auto target=static_cast<std::int64_t>(m_position)+2;
    std::size_t guard=0;
    while (m_dpcm_position != target) {
        if (++guard > 1024U*1024U) { fault=Swp00StreamFault::CompressedStreamRunaway; return false; }
        std::uint8_t in{};
        if (!read_byte(w,n,m_dpcm_position,in)) { fault=Swp00StreamFault::AddressOutOfRange; return false; }
        dpcm_step(in); ++m_dpcm_position;
    }
    a=m_dpcm_sample0; b=m_dpcm_sample1; return true;
}
std::uint32_t Swp00SampleStream::pitch_step() const noexcept {
    const auto p=s16(m_config.pitch);
    const auto exp=static_cast<int>(asr(p,12));
    const auto shift=static_cast<unsigned>(8+exp);
    return ((static_cast<std::uint32_t>(m_config.pitch&0x0FFFU)<<shift)>>4U);
}
Swp00StreamResult Swp00SampleStream::next(const std::uint8_t* w,std::size_t n,std::int32_t fmod) noexcept {
    if (!w || !n) return {0,false,Swp00StreamFault::MissingWaveRom};
    if (m_done) return {m_last_sample,false,Swp00StreamFault::None};
    std::int16_t a{},b{}; bool ok=false;
    auto fault=Swp00StreamFault::AddressOutOfRange;
    switch (m_config.format>>6U) {
    case 0: ok=decode_16(w,n,a,b); break;
    case 1: ok=decode_12(w,n,a,b); break;
    case 2: ok=decode_8(w,n,a,b); break;
    case 3: ok=decode_compressed8(w,n,a,b,fault); break;
    default: return {0,false,Swp00StreamFault::InvalidFormat};
    }
    if (!ok) return {0,false,fault};
    const auto interp=static_cast<std::int32_t>((m_position_fraction>>6U)&0x1FFU);
    const auto diff=static_cast<std::int32_t>(b)-static_cast<std::int32_t>(a);
    const auto prod=static_cast<std::int64_t>(diff)*interp;
    const auto out=static_cast<std::int32_t>(a)+static_cast<std::int32_t>(asr(prod,10)*2);
    const auto step=static_cast<std::int64_t>(pitch_step())+static_cast<std::int64_t>(fmod)*16;
    const auto next=static_cast<std::int64_t>(m_position_fraction)+step;
    if (next<0 || next>std::numeric_limits<std::uint32_t>::max()) return {0,false,Swp00StreamFault::InvalidFormat};
    m_position_fraction=static_cast<std::uint32_t>(next);
    bool ended=false;
    if (m_position_fraction>=0x8000U) {
        m_position+=static_cast<std::int32_t>(m_position_fraction>>15U);
        m_position_fraction&=0x7FFFU;
        if (m_position>=static_cast<std::int32_t>(m_config.loop_samples)) {
            if (m_config.loop_samples) {
                m_position-=m_config.loop_samples;
                if ((m_config.format&0xC0U)!=0xC0U) {
                    m_position_fraction+=(static_cast<std::uint32_t>(m_config.format)<<9U)&0x7E00U;
                    if (m_position_fraction>=0x8000U) ++m_position;
                    m_position_fraction&=0x7FFFU;
                }
                m_dpcm_position=1;
            } else {
                m_done=true; m_last_sample=static_cast<std::int16_t>(out); ended=true;
            }
        }
    }
    return {static_cast<std::int16_t>(out),ended,Swp00StreamFault::None};
}
} // namespace qs300
