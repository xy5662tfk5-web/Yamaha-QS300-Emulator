#include "qs300/crc32.hpp"
#include "qs300/bundle.hpp"
#include "qs300/swp00_sample_stream.hpp"
#include "qs300/swp00_voice_blocks.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>
#include <string>

int main() {
    const std::string known = "123456789";
    const auto actual = qs300::crc32(std::string_view(known));
    if (actual != 0xCBF43926U) return EXIT_FAILURE;
    if (qs300::hex32(0x4261C0BCU) != "0x4261C0BC") return EXIT_FAILURE;

    {
        const std::vector<std::uint8_t> rom{0, 0, 0x80, 0x7F, 0, 0};
        qs300::Swp00StreamConfig cfg;
        cfg.loop_anchor_address = 2; cfg.format = 0x80;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto first = stream.next(rom.data(), rom.size());
        if (!first || first.sample != static_cast<std::int16_t>(-32768)) return EXIT_FAILURE;
    }
    {
        const std::vector<std::uint8_t> rom{0x80, 0x7F, 0, 0};
        qs300::Swp00StreamConfig cfg;
        cfg.format = 0x80; cfg.initial_phase = 0x2000;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto sample = stream.next(rom.data(), rom.size());
        if (!sample || sample.sample != -128) return EXIT_FAILURE;
    }
    {
        const std::vector<std::uint8_t> rom{0x12,0x34,0x56,0x78,0x9A,0xBC,0,0};
        qs300::Swp00StreamConfig cfg; cfg.format = 0x40;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto sample = stream.next(rom.data(), rom.size());
        if (!sample || sample.sample != 0x4120) return EXIT_FAILURE;
    }
    {
        const std::vector<std::uint8_t> rom{0,0,0x1F,0x1F,0,0};
        qs300::Swp00StreamConfig cfg;
        cfg.loop_anchor_address=1; cfg.format=0xC0; cfg.loop_samples=10; cfg.pitch=0x0800;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto a=stream.next(rom.data(),rom.size());
        const auto b=stream.next(rom.data(),rom.size());
        if (!a || !b || a.sample!=0 || b.sample!=31) return EXIT_FAILURE;
    }
    {
        const std::vector<std::uint8_t> rom{0,0};
        qs300::Swp00StreamConfig cfg; cfg.loop_anchor_address=0x1000; cfg.format=0x80;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto sample=stream.next(rom.data(),rom.size());
        if (sample || sample.fault!=qs300::Swp00StreamFault::AddressOutOfRange) return EXIT_FAILURE;
    }

    if (qs300::Swp00VoiceChannel::interpolation_step(0x78,0)!=31U ||
        qs300::Swp00VoiceChannel::interpolation_step(0,0)!=1U ||
        qs300::Swp00VoiceChannel::interpolation_step(0,1)!=0U) return EXIT_FAILURE;

    {
        qs300::Swp00VoiceChannel channel;
        const auto disabled=channel.advance_lfo();
        if (disabled.amplitude!=0U || disabled.frequency!=0 || disabled.filter!=0) return EXIT_FAILURE;
        channel.write_register(0x23,0x1F);
        channel.write_register(0x24,0x00);
        channel.write_register(0x25,0x20);
        const auto enabled=channel.advance_lfo();
        if (enabled.frequency!=-32) return EXIT_FAILURE;
    }

    {
        qs300::Swp00VoiceChannel channel;
        channel.write_register(0x2A,0x00);
        channel.write_register(0x2B,0x00);
        channel.write_register(0x2C,0x00);
        channel.write_register(0x2D,0x00);
        channel.write_register(0x2E,0x00);
        channel.write_register(0x2F,0x00);
        channel.key_on();
        qs300::Swp00ChannelBus bus{};
        for (std::uint32_t i=0;i<64U;++i) {
            const auto modulation=channel.advance_lfo();
            bus=channel.process_sample(1000,i,modulation);
        }
        if (bus.dry_left<=0 || bus.dry_left!=bus.dry_right ||
            bus.dry_left!=bus.reverb || bus.dry_left!=bus.chorus_left ||
            bus.dry_left!=bus.variation_right) return EXIT_FAILURE;
        channel.trigger_release();
        if (!channel.active()) return EXIT_FAILURE;
    }

    std::cout << "QS300 core, SWP00 sample-stream and AWM2 voice-block tests passed\n";
    return EXIT_SUCCESS;
}
