#include "qs300/swp00_voice_runtime.hpp"
namespace qs300 {
void Swp00VoiceRuntime::configure(const Swp00StreamConfig& stream,const std::array<std::uint8_t,16>& registers) noexcept {
    m_stream.configure(stream);
    m_channel.clear();
    m_stream_faulted = false;
    for(std::size_t i=0;i<registers.size();++i)
        (void)m_channel.write_register(static_cast<std::uint8_t>(0x20U+i),registers[i]);
}
void Swp00VoiceRuntime::set_pitch(std::uint16_t pitch) noexcept { m_stream.set_pitch(pitch); }
void Swp00VoiceRuntime::clear() noexcept {
    m_stream.reset();
    m_channel.clear();
    m_stream_faulted = false;
}
void Swp00VoiceRuntime::key_on() noexcept {
    m_stream.key_on();
    m_channel.key_on();
    m_stream_faulted = false;
}
void Swp00VoiceRuntime::trigger_release(std::uint8_t release_speed) noexcept { m_channel.trigger_release(release_speed); }
bool Swp00VoiceRuntime::write_register(std::uint8_t reg,std::uint8_t value) noexcept {
    return m_channel.write_register(reg,value);
}
bool Swp00VoiceRuntime::active() const noexcept { return m_channel.active(); }
Swp00VoiceRuntimeResult Swp00VoiceRuntime::next(const std::uint8_t* wave,std::size_t size,std::uint32_t counter) noexcept {
    const auto modulation=m_channel.advance_lfo();
    if(!m_channel.active()) return {{},Swp00StreamFault::None,false,false};

    // Once the ROM stream faults, stop touching the invalid address but keep
    // advancing the AWM2 envelope with silence until the slot becomes idle.
    if(m_stream_faulted) {
        const auto buses=m_channel.process_sample(0,counter,modulation);
        return {buses,Swp00StreamFault::None,m_channel.active(),false};
    }

    const auto sample=m_stream.next(wave,size,modulation.frequency);
    if(!sample) {
        m_stream_faulted = true;
        m_channel.trigger_release();
        const auto buses=m_channel.process_sample(0,counter,modulation);
        return {buses,sample.fault,m_channel.active(),false};
    }
    if(sample.ended) m_channel.trigger_release();
    const auto buses=m_channel.process_sample(sample.sample,counter,modulation);
    return {buses,Swp00StreamFault::None,m_channel.active(),sample.ended};
}
} // namespace qs300
