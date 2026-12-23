#include "qs300/crc32.hpp"
#include "qs300/bundle.hpp"
#include "qs300/swp00_sample_stream.hpp"
#include "qs300/swp00_voice_blocks.hpp"
#include "qs300/swp00_voice_runtime.hpp"
#include "qs300/swp00_device_core.hpp"
#include "qs300/swp00_meg_register_file.hpp"
#include "qs300/swp00_meg_processor.hpp"
#include "qs300/reference_voice_bank.hpp"
#include "qs300/swp00_output_scale.hpp"
#include "qs300/swp00_h8_pitch.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>
#include <string>
#include <array>
#include <filesystem>
#include <cmath>

int main() {
    {
        constexpr auto denominator = qs300::kSwp00OutputDenominator;
        if (denominator != 0x800000 ||
            qs300::swp00_to_float(0) != 0.0f ||
            qs300::swp00_to_float(denominator) != 1.0f ||
            qs300::swp00_to_float(-denominator) != -1.0f ||
            qs300::swp00_to_float(denominator * 2) != 1.0f ||
            qs300::swp00_to_float(-denominator * 2) != -1.0f ||
            qs300::swp00_to_pcm16(0) != 0 ||
            qs300::swp00_to_pcm16(denominator) != 32767 ||
            qs300::swp00_to_pcm16(-denominator) != -32768 ||
            qs300::swp00_to_pcm16(denominator / 2) != 16384 ||
            qs300::swp00_to_pcm16(-denominator / 2) != -16384)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false); } while (false);
    }
    {
        if (qs300::swp00_h8_pitch_bend_sensitivity_code(0U) != 0x40U ||
            qs300::swp00_h8_pitch_bend_sensitivity_code(2U) != 0x42U ||
            qs300::swp00_h8_pitch_bend_sensitivity_code(24U) != 0x58U ||
            qs300::swp00_h8_pitch_bend_sensitivity_code(127U) != 0x58U)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        const auto range2 = qs300::swp00_h8_pitch_bend_sensitivity_code(2U);
        if (qs300::swp00_h8_pitch_bend_cents(range2, 0x0000U) != -200 ||
            qs300::swp00_h8_pitch_bend_cents(range2, 0x2000U) != 0 ||
            qs300::swp00_h8_pitch_bend_cents(range2, 0x3FFDU) != 199 ||
            qs300::swp00_h8_pitch_bend_cents(range2, 0x3FFEU) != 200 ||
            qs300::swp00_h8_pitch_bend_cents(range2, 0x3FFFU) != 200 ||
            qs300::swp00_h8_pitch_bend_cents(
                qs300::swp00_h8_pitch_bend_sensitivity_code(24U), 0x0000U) != -2400 ||
            qs300::swp00_h8_pitch_bend_cents(
                qs300::swp00_h8_pitch_bend_sensitivity_code(24U), 0x3FFFU) != 2400 ||
            qs300::swp00_h8_pitch_bend_cents(
                qs300::swp00_h8_pitch_bend_sensitivity_code(0U), 0x3FFFU) != 0)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }

    if (qs300::crc32(std::string_view("123456789")) != 0xCBF43926U) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    if (qs300::hex32(0x4261C0BCU) != "0x4261C0BC") do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

    {
        const std::array<std::uint8_t, 16> baseProfile{
            0x27, 0xFF, 0x00, 0x00, 0x80, 0x00, 0xFF, 0x00,
            0x03, 0x10, 0xFF, 0x00, 0xFF, 0xFF, 0x00, 0x00
        };
        const auto neutral = qs300::ReferenceVoiceRenderer::apply_control_overrides(
            baseProfile, 127U, 111U, 0U);
        if (neutral != baseProfile)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        const auto extreme = qs300::ReferenceVoiceRenderer::apply_control_overrides(
            baseProfile, 0U, 127U, 127U);
        if (extreme[0] != 0x00U || extreme[1] != 0x00U ||
            extreme[6] != 0x80U || extreme[7] != 0xFFU ||
            qs300::ReferenceVoiceRenderer::release_speed_register(0U) != 0xFFU ||
            qs300::ReferenceVoiceRenderer::release_speed_register(64U) != 0xEFU ||
            qs300::ReferenceVoiceRenderer::release_speed_register(127U) != 0xE0U)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }

    {
        constexpr std::size_t waveBytes = 4194304U;
        // These address triples are copied from the validated private QS300
        // RuntimeBundle catalog. They cover all three formats and the
        // compressed8 no-pre-loop seed case.
        if (!qs300::swp00_sample_address_matches(
                0x1000U, 0x0100U, 0x1010U, 8U, 0x00U, waveBytes) ||
            !qs300::swp00_sample_address_matches(
                0x23E7BFU, 0x7EFEU, 0x242786U, 16328U, 0xCEU, waveBytes) ||
            !qs300::swp00_sample_address_matches(
                0x35476EU, 0x030EU, 0x35497AU, 349U, 0x48U, waveBytes) ||
            !qs300::swp00_sample_address_matches(
                0x37E306U, 0x171BU, 0x37F8E4U, 5598U, 0x80U, waveBytes) ||
            !qs300::swp00_sample_address_matches(
                0x1BCCEAU, 0x0A92U, 0x1BCCEAU, 0U, 0xDFU, waveBytes) ||
            qs300::swp00_sample_address_matches(
                0x23E7BEU, 0x7EFEU, 0x242786U, 16328U, 0xCEU, waveBytes) ||
            qs300::swp00_sample_address_matches(
                0x23E7BFU, 0x7EFEU, 0x242786U, 16328U, 0xCEU, 0x100000U))
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }

    {
        std::vector<std::uint8_t> normalizedSubCpu(0x80000U, 0U);
        constexpr std::size_t pitchTableAddress = 0x2D99AU;
        for (std::size_t i = 0; i < 1201U; ++i) {
            const auto word = static_cast<std::uint16_t>(std::llround(
                2048.0 * std::exp2(-static_cast<double>(i) / 1200.0)));
            normalizedSubCpu[pitchTableAddress + i * 2U] =
                static_cast<std::uint8_t>(word >> 8U);
            normalizedSubCpu[pitchTableAddress + i * 2U + 1U] =
                static_cast<std::uint8_t>(word & 0xFFU);
        }
        qs300::ReferenceVoiceRenderer firmwarePitchRenderer;
        std::string pitchError;
        if (!firmwarePitchRenderer.load_firmware_pitch_curve(normalizedSubCpu, pitchError) ||
            !firmwarePitchRenderer.firmware_pitch_curve_ready() ||
            firmwarePitchRenderer.transpose_pitch_word_from_firmware(0x0800U, 0.0) != 0x0800U ||
            firmwarePitchRenderer.transpose_pitch_word_from_firmware(0x0800U, 1.0) != 0x1401U ||
            firmwarePitchRenderer.transpose_pitch_word_from_firmware(0x0800U, -1.0) != 0x07FFU ||
            firmwarePitchRenderer.transpose_pitch_word_from_firmware(0x0800U, 100.0) != 0x143DU ||
            firmwarePitchRenderer.transpose_pitch_word_from_firmware(0x0800U, -100.0) != 0x078DU ||
            firmwarePitchRenderer.transpose_pitch_word_from_firmware(0x0800U, 700.0) != 0x15FEU ||
            firmwarePitchRenderer.transpose_pitch_word_from_firmware(0x0800U, 1200.0) != 0x1800U ||
            firmwarePitchRenderer.transpose_pitch_word_from_firmware(0x0800U, -1200.0) != 0xF800U)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        auto invalidPitchRom = normalizedSubCpu;
        invalidPitchRom[pitchTableAddress + 200U] ^= 0x01U;
        qs300::ReferenceVoiceRenderer invalidPitchRenderer;
        if (invalidPitchRenderer.load_firmware_pitch_curve(invalidPitchRom, pitchError) ||
            invalidPitchRenderer.firmware_pitch_curve_ready() || pitchError.empty())
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }

    {
        if (qs300::ReferenceVoiceRenderer::transpose_pitch_word(0x0800U, 0.0) != 0x0800U ||
            qs300::ReferenceVoiceRenderer::transpose_pitch_word(0x0800U, 1200.0) != 0x1800U ||
            qs300::ReferenceVoiceRenderer::transpose_pitch_word(0x0800U, -1200.0) != 0xF800U ||
            qs300::ReferenceVoiceRenderer::transpose_pitch_word(0x0800U, 700.0) != 0x15FEU)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        qs300::ReferenceVoiceRenderer renderer;
        std::string error;
        const auto missing = std::filesystem::temp_directory_path() /
                             "qs300-runtime-bundle-that-does-not-exist";
        if (renderer.load_bundle(missing, error) || error.empty() || renderer.bundle_ready())
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }

    {
        qs300::Swp00MegRegisterFile meg;
        std::uint8_t byte=0;
        std::uint16_t word=0;
        if(!meg.write_byte(0x180,0x12)||!meg.write_byte(0x181,0x34))do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(!meg.read_byte(0x180,byte)||byte!=0x12||!meg.read_byte(0x181,byte)||byte!=0x34)do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(!meg.read_offset_word(0,word)||word!=0x1234)do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(!meg.write_byte(0x1FE,0xAB)||!meg.write_byte(0x1FF,0xCD)||
           !meg.read_offset_word(63,word)||word!=0xABCD)do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(!meg.write_byte(0x200,0x56)||!meg.write_byte(0x201,0x78)||
           !meg.read_constant_word(0,word)||word!=0x5678)do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(!meg.write_byte(0x37E,0x9A)||!meg.write_byte(0x37F,0xBC)||
           !meg.read_constant_word(191,word)||word!=0x9ABC)do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(!meg.write_byte(0x004,0xC2)||meg.meg_control()!=0xC2||
           !meg.read_byte(0x004,byte)||byte!=0xC2)do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(meg.write_byte(0x17F,0xFF)||meg.write_byte(0x380,0xFF)||
           meg.read_byte(0x17F,byte)||meg.read_byte(0x380,byte))do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(meg.read_offset_word(64,word)||meg.read_constant_word(192,word))do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        meg.reset();
        if(!meg.read_offset_word(0,word)||word!=0||
           !meg.read_constant_word(0,word)||word!=0||meg.meg_control()!=0)do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }

    {
        qs300::Swp00MegProcessor processor;
        qs300::Swp00ChannelBus input{};
        input.dry_left = 123456;
        input.dry_right = -65472;
        input.reverb = 1000;
        input.chorus_left = 2000;
        input.chorus_right = -1500;
        input.variation_left = 2500;
        input.variation_right = 3000;

        // Until firmware-derived MEG registers are supplied, the processor is a
        // deliberate dry bypass so the experimental AWM2 path stays audible.
        auto output = processor.process(input);
        if (processor.configured() || output.left != input.dry_left ||
            output.right != input.dry_right)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        qs300::Swp00MegRegisterFile registers;
        if (!processor.load_registers(registers) || !processor.configured() ||
            processor.control() != registers.meg_control())
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        output = processor.process(input);
        if (output.left != 0 || output.right != 0)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        // With unity dry coefficients and zero effect coefficients, the
        // configured DSP path preserves dry audio without adding wet buses.
        if (!registers.write_byte(0x37CU, 0x00U) ||
            !registers.write_byte(0x37DU, 0x80U) ||
            !registers.write_byte(0x202U, 0x00U) ||
            !registers.write_byte(0x203U, 0x80U))
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        // Run all four Variation selectors through the live MEG processing
        // branch. Zeroed wet coefficients make output deterministic while
        // still exercising each branch, Chorus, Reverb and buffer updates.
        constexpr std::array<std::uint8_t, 4> variation_modes{
            0x00U, 0x40U, 0x80U, 0xC0U
        };
        for (const auto mode : variation_modes) {
            if (!registers.write_byte(0x004U, mode) ||
                !processor.load_registers(registers))
                do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
            output = processor.process(input);
            if (output.left != input.dry_left || output.right != input.dry_right ||
                processor.control() != mode)
                do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        }

        // The SWP00 MEG output path clamps to signed 18-bit values after
        // shifting six bits, then restores the pre-DAC accumulator scale.
        qs300::Swp00ChannelBus hot{};
        hot.dry_left = 0x900000;
        hot.dry_right = -0x900000;
        output = processor.process(hot);
        if (output.left != 0x1FFFF * 64 || output.right != -0x20000 * 64)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        processor.reset();
        if (processor.configured())
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        output = processor.process(input);
        if (output.left != input.dry_left || output.right != input.dry_right)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }

    {
        const std::vector<std::uint8_t> rom{
            0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70,
            0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70,
            0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70
        };
        qs300::Swp00StreamConfig cfg;
        cfg.loop_anchor_address = 0U;
        cfg.loop_samples = 16U;
        cfg.format = 0x80U;
        cfg.pitch = 0x0800U;
        qs300::Swp00SampleStream stream(cfg);
        stream.key_on();
        if (!stream.next(rom.data(), rom.size()) ||
            stream.sample_position() != 1)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        stream.set_pitch(0x1800U);
        if (!stream.next(rom.data(), rom.size()) ||
            stream.sample_position() != 3)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        const std::vector<std::uint8_t> rom{0,0,0x80,0x7F,0,0};
        qs300::Swp00StreamConfig cfg; cfg.loop_anchor_address=2; cfg.format=0x80;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto sample=stream.next(rom.data(),rom.size());
        if (!sample || sample.sample != static_cast<std::int16_t>(-32768)) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        const std::vector<std::uint8_t> rom{0x80,0x7F,0,0};
        qs300::Swp00StreamConfig cfg; cfg.format=0x80; cfg.initial_phase=0x2000;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto sample=stream.next(rom.data(),rom.size());
        if (!sample || sample.sample!=-128) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        const std::vector<std::uint8_t> rom{0x12,0x34,0x56,0x78,0x9A,0xBC,0,0};
        qs300::Swp00StreamConfig cfg; cfg.format=0x40;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto sample=stream.next(rom.data(),rom.size());
        if (!sample || sample.sample!=0x4120) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        const std::vector<std::uint8_t> rom{0,0,0x1F,0x1F,0,0};
        qs300::Swp00StreamConfig cfg; cfg.loop_anchor_address=1; cfg.format=0xC0; cfg.loop_samples=10; cfg.pitch=0x0800;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto a=stream.next(rom.data(),rom.size()); const auto b=stream.next(rom.data(),rom.size());
        if (!a || !b || a.sample!=0 || b.sample!=31) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        const std::vector<std::uint8_t> rom{0,0};
        qs300::Swp00StreamConfig cfg; cfg.loop_anchor_address=0x1000; cfg.format=0x80;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        const auto sample=stream.next(rom.data(),rom.size());
        if (sample || sample.fault!=qs300::Swp00StreamFault::AddressOutOfRange) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    if(qs300::Swp00VoiceChannel::interpolation_step(0x78,0)!=31U ||
       qs300::Swp00VoiceChannel::interpolation_step(0,0)!=1U ||
       qs300::Swp00VoiceChannel::interpolation_step(0,1)!=0U) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    {
        qs300::Swp00VoiceChannel channel;
        const auto disabled=channel.advance_lfo();
        if(disabled.amplitude!=0U||disabled.frequency!=0||disabled.filter!=0) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        channel.write_register(0x23,0x1F); channel.write_register(0x24,0); channel.write_register(0x25,0x20);
        const auto enabled=channel.advance_lfo();
        if(enabled.frequency!=-32) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        qs300::Swp00VoiceChannel channel;
        for(std::uint8_t reg=0x2A;reg<=0x2F;++reg) channel.write_register(reg,0);
        channel.key_on();
        qs300::Swp00ChannelBus bus{};
        for(std::uint32_t i=0;i<64U;++i) {
            const auto modulation=channel.advance_lfo();
            bus=channel.process_sample(1000,i,modulation);
        }
        if(bus.dry_left<=0||bus.dry_left!=bus.dry_right||bus.dry_left!=bus.reverb||
           bus.dry_left!=bus.chorus_left||bus.dry_left!=bus.variation_right) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        channel.trigger_release();
        if(!channel.active()) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        qs300::Swp00VoiceChannel timed;
        timed.write_register(0x20,0x27); // set K to 0xfff
        timed.write_register(0x21,0xFF);
        timed.write_register(0x26,0x78); // timed attack, fast counter
        timed.write_register(0x27,0x00); // timed mode selector
        timed.write_register(0x2B,0x00); // enable dry path at unity gain
        timed.write_register(0x2E,0x00); // global attenuation = 0
        timed.write_register(0x2F,0x00); // center pan
        timed.key_on();
        (void)timed.process_sample(1000,0,{});
        const auto second=timed.process_sample(1000,1,{});
        // MAME timed mode outputs envelope attenuation 0 while the internal
        // time counter advances, so the second sample remains at unity gain.
        if(second.dry_left!=64000) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        qs300::Swp00VoiceChannel sustained;
        sustained.write_register(0x26, 0xFF); // normal attack, fastest profile speed
        sustained.write_register(0x27, 0x00); // start at full level
        sustained.write_register(0x28, 0x03); // initial decay speed
        sustained.write_register(0x29, 0x10); // sustain target = 0x100 attenuation
        sustained.write_register(0x2B, 0x00);
        sustained.write_register(0x2E, 0x00);
        sustained.key_on();

        for (std::uint32_t i = 0; i < 400000U; ++i) {
            const auto modulation = sustained.advance_lfo();
            (void)sustained.process_sample(1000, i, modulation);
        }
        if (!sustained.active() || sustained.envelope_level() < 0x100U)
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        // SWP00 key-off writes decay speed with bit 7 set and target 0xFF.
        sustained.trigger_release(0xE0U);
        for (std::uint32_t i = 400000U; i < 410000U; ++i) {
            const auto modulation = sustained.advance_lfo();
            (void)sustained.process_sample(1000, i, modulation);
        }
        if (sustained.active())
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        std::vector<std::uint8_t> rom(32U,0x40U);
        qs300::Swp00StreamConfig stream; stream.loop_anchor_address=0; stream.loop_samples=8;
        stream.pitch=0x0800; stream.format=0x80;
        std::array<std::uint8_t,16> regs{}; regs[0]=0x27; regs[1]=0xFF; regs[4]=0x80;
        qs300::Swp00VoiceRuntime voice; voice.configure(stream,regs); voice.key_on();
        for(std::uint32_t i=0;i<32U;++i) {
            const auto result=voice.next(rom.data(),rom.size(),i);
            if(!result) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        }
        if(!voice.active()) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        voice.clear();
        if(voice.active()) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        const std::vector<std::uint8_t> rom{0x40,0x40,0x40,0x40};
        qs300::Swp00StreamConfig stream; stream.loop_anchor_address=0;
        stream.pitch=0x0800; stream.format=0x80;
        std::array<std::uint8_t,16> regs{}; regs[0]=0x27; regs[1]=0xFF; regs[4]=0x80;
        qs300::Swp00VoiceRuntime voice; voice.configure(stream,regs); voice.key_on();
        const auto result=voice.next(rom.data(),rom.size(),0);
        if(!result||!result.stream_ended) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        const std::vector<std::uint8_t> rom(16U,0x40U);
        qs300::Swp00StreamConfig stream;
        stream.loop_anchor_address = 0x1000U; // deliberately invalid Wave ROM address
        stream.format = 0x80U;
        std::array<std::uint8_t, 16> regs{};
        regs[6] = 0xFFU; // normal attack mode
        qs300::Swp00VoiceRuntime voice;
        voice.configure(stream, regs);
        voice.key_on();
        const auto first = voice.next(rom.data(), rom.size(), 0U);
        if (first || first.fault != qs300::Swp00StreamFault::AddressOutOfRange ||
            !voice.active())
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        for (std::uint32_t i = 1U; i < 10000U && voice.active(); ++i)
            (void)voice.next(rom.data(), rom.size(), i);
        if (voice.active())
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);

        voice.clear();
        if (voice.active())
            do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    {
        const std::vector<std::uint8_t> rom(64U,0x40U);
        qs300::Swp00StreamConfig stream; stream.loop_anchor_address=0; stream.loop_samples=8;
        stream.pitch=0x0800; stream.format=0x80;
        std::array<std::uint8_t,16> regs{}; regs[0]=0x27; regs[1]=0xFF; regs[4]=0x80;
        qs300::Swp00DeviceCore core;
        if(core.configure_channel(qs300::kSwp00ChannelCount,stream,regs)||core.key_on(0)) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        for(std::size_t c=0;c<qs300::kSwp00ChannelCount;++c)
            if(!core.configure_channel(c,stream,regs)||!core.key_on(c)) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        const auto mixed=core.render_sample(rom.data(),rom.size(),0);
        if(mixed.active_channels!=0xFFFFFFFFU||mixed.fault_channels!=0U) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
        if(!core.trigger_release(31U)||core.channel_active(qs300::kSwp00ChannelCount)) do { std::cerr << "qs300_core_test failure at line " << __LINE__ << '\n'; return EXIT_FAILURE; } while (false);
    }
    std::cout << "QS300 core, SWP00 sample-stream, AWM2, one-channel runtime and 32-channel core tests passed\n";
    return EXIT_SUCCESS;
}
