#include "qs300/bundle.hpp"
#include "qs300/crc32.hpp"
#include "qs300/swp00_sample_stream.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

int main() {
    if (qs300::crc32(std::string_view("123456789")) != 0xCBF43926U) return EXIT_FAILURE;
    if (qs300::hex32(0x4261C0BCU) != "0x4261C0BC") return EXIT_FAILURE;

    // PCM8, signed bytes expanded to 16-bit MSB-aligned samples.
    {
        const std::vector<std::uint8_t> rom{0, 0, 0x80, 0x7F, 0, 0};
        qs300::Swp00StreamConfig cfg;
        cfg.loop_anchor_address = 2; cfg.format = 0x80;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto s = stream.next(rom.data(), rom.size());
        if (!s || s.sample != -32768) return EXIT_FAILURE;
    }
    // 9-bit fractional interpolation halfway between signed PCM8 values.
    {
        const std::vector<std::uint8_t> rom{0x80, 0x7F, 0, 0};
        qs300::Swp00StreamConfig cfg;
        cfg.format = 0x80; cfg.initial_phase = 0x2000;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto s = stream.next(rom.data(), rom.size());
        if (!s || s.sample != -128) return EXIT_FAILURE;
    }
    // Packed 12-bit sample unpack.
    {
        const std::vector<std::uint8_t> rom{0x12,0x34,0x56,0x78,0x9A,0xBC,0,0};
        qs300::Swp00StreamConfig cfg; cfg.format = 0x40;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto s = stream.next(rom.data(), rom.size());
        if (!s || s.sample != 0x4120) return EXIT_FAILURE;
    }
    // Compressed-8 DPCM predictor and interpolation path.
    {
        const std::vector<std::uint8_t> rom{0,0,0x1F,0x1F,0,0};
        qs300::Swp00StreamConfig cfg;
        cfg.loop_anchor_address=1; cfg.format=0xC0; cfg.loop_samples=10; cfg.pitch=0x0800;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto a=stream.next(rom.data(),rom.size());
        const auto b=stream.next(rom.data(),rom.size());
        if (!a || !b || a.sample!=0 || b.sample!=31) return EXIT_FAILURE;
    }
    // Reads beyond the ROM must fail closed.
    {
        const std::vector<std::uint8_t> rom{0,0};
        qs300::Swp00StreamConfig cfg; cfg.loop_anchor_address=0x1000; cfg.format=0x80;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto s=stream.next(rom.data(),rom.size());
        if (s || s.fault!=qs300::Swp00StreamFault::AddressOutOfRange) return EXIT_FAILURE;
    }
    std::cout << "QS300 core and SWP00 sample-stream tests passed\n";
    return EXIT_SUCCESS;
}
