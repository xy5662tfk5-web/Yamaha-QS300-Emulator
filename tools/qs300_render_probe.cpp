#include "qs300/reference_voice_bank.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
void write_u16(std::ofstream& out, std::uint16_t value) {
    const char bytes[2]{
        static_cast<char>(value & 0xFFU),
        static_cast<char>((value >> 8U) & 0xFFU)
    };
    out.write(bytes, sizeof(bytes));
}
void write_u32(std::ofstream& out, std::uint32_t value) {
    const char bytes[4]{
        static_cast<char>(value & 0xFFU),
        static_cast<char>((value >> 8U) & 0xFFU),
        static_cast<char>((value >> 16U) & 0xFFU),
        static_cast<char>((value >> 24U) & 0xFFU)
    };
    out.write(bytes, sizeof(bytes));
}
bool write_wav(const std::string& path, const std::vector<std::int16_t>& pcm,
               std::uint32_t sample_rate) {
    if ((pcm.size() & 1U) != 0U)
        return false;
    const auto data_bytes = static_cast<std::uint32_t>(pcm.size() * sizeof(std::int16_t));
    std::ofstream out(path, std::ios::binary);
    if (!out)
        return false;

    out.write("RIFF", 4);
    write_u32(out, 36U + data_bytes);
    out.write("WAVEfmt ", 8);
    write_u32(out, 16U);
    write_u16(out, 1U); // PCM
    write_u16(out, 2U); // stereo
    write_u32(out, sample_rate);
    write_u32(out, sample_rate * 4U);
    write_u16(out, 4U);
    write_u16(out, 16U);
    out.write("data", 4);
    write_u32(out, data_bytes);
    for (const auto sample : pcm)
        write_u16(out, static_cast<std::uint16_t>(sample));
    return static_cast<bool>(out);
}

bool parse_u32(const char* text, std::uint32_t& value) {
    try {
        std::size_t used = 0;
        const auto parsed = std::stoul(text, &used, 0);
        if (used != std::string(text).size() || parsed > 0xFFFFFFFFUL)
            return false;
        value = static_cast<std::uint32_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 8) {
        std::cerr
            << "Usage: qs300_render_probe <RuntimeBundle-dir> <bankMSB> <bankLSB> "
               "<program-1..128> <key-0..127> <velocity-1..127> <output.wav>\n";
        return 2;
    }

    std::uint32_t bank_msb = 0, bank_lsb = 0, program = 0, key = 0, velocity = 0;
    if (!parse_u32(argv[2], bank_msb) || !parse_u32(argv[3], bank_lsb) ||
        !parse_u32(argv[4], program) || !parse_u32(argv[5], key) ||
        !parse_u32(argv[6], velocity) || bank_msb > 127U || bank_lsb > 127U ||
        program < 1U || program > 128U || key > 127U ||
        velocity < 1U || velocity > 127U) {
        std::cerr << "Invalid bank/program/key/velocity selector\n";
        return 2;
    }

    qs300::ReferenceVoiceRenderer renderer;
    std::string error;
    if (!renderer.load_bundle(argv[1], error)) {
        std::cerr << error << '\n';
        return 1;
    }
    const auto& summary = renderer.summary();
    std::cout << "Loaded QS300 community/reference RuntimeBundle\n"
              << "Wave ROM: " << summary.wave_rom_bytes
              << " bytes, CRC32 0x" << std::hex << summary.wave_rom_crc32 << std::dec << '\n'
              << "Sample records: " << summary.sample_records
              << ", voice zones: " << summary.voice_zones
              << ", selectors: " << summary.selectors << '\n'
              << "WARNING: these are community/reference voices; zone control profiles are provisional.\n";

    renderer.set_program(static_cast<std::uint8_t>(bank_msb),
                         static_cast<std::uint8_t>(bank_lsb),
                         static_cast<std::uint8_t>(program));
    constexpr std::uint32_t sample_rate = 44100U;
    constexpr std::uint32_t total_frames = sample_rate * 2U;
    constexpr std::uint32_t note_frames = sample_rate / 2U;
    const auto started = renderer.note_on(0U, static_cast<std::uint8_t>(key),
                                           static_cast<std::uint8_t>(velocity),
                                           static_cast<double>(sample_rate));
    if (started == 0U) {
        std::cerr << "No voice zone matches this bank/program/key/velocity selector\n";
        return 1;
    }

    std::vector<std::int16_t> pcm;
    pcm.reserve(static_cast<std::size_t>(total_frames) * 2U);
    std::uint64_t square_sum = 0;
    std::uint64_t nonzero_frames = 0;
    std::uint32_t peak = 0;
    std::uint32_t fault_channels = 0;

    for (std::uint32_t frame_index = 0; frame_index < total_frames; ++frame_index) {
        if (frame_index == note_frames)
            renderer.note_off(0U, static_cast<std::uint8_t>(key));

        const auto frame = renderer.render_sample();
        fault_channels |= frame.fault_channels;
        const auto left = static_cast<std::int16_t>(
            std::clamp(frame.dry_left, -32768, 32767));
        const auto right = static_cast<std::int16_t>(
            std::clamp(frame.dry_right, -32768, 32767));
        pcm.push_back(left);
        pcm.push_back(right);
        const auto magnitude_l = static_cast<std::uint32_t>(
            std::abs(static_cast<std::int32_t>(left)));
        const auto magnitude_r = static_cast<std::uint32_t>(
            std::abs(static_cast<std::int32_t>(right)));
        peak = std::max(peak, std::max(magnitude_l, magnitude_r));
        square_sum += static_cast<std::uint64_t>(magnitude_l) * magnitude_l;
        square_sum += static_cast<std::uint64_t>(magnitude_r) * magnitude_r;
        if (left != 0 || right != 0)
            ++nonzero_frames;
    }

    if (!write_wav(argv[7], pcm, sample_rate)) {
        std::cerr << "Could not write WAV output: " << argv[7] << '\n';
        return 1;
    }

    const auto sample_count = static_cast<double>(pcm.size());
    const auto rms = sample_count > 0.0
        ? std::sqrt(static_cast<double>(square_sum) / sample_count) : 0.0;
    std::cout << "Started AWM2 elements: " << started << '\n'
              << "Non-zero stereo frames: " << nonzero_frames << " / " << total_frames << '\n'
              << "Peak: " << peak << ", RMS: " << rms << '\n'
              << "SWP00 stream fault channels: 0x" << std::hex << fault_channels << std::dec << '\n'
              << "Wrote 44.1 kHz stereo dry WAV: " << argv[7] << '\n';
    return fault_channels == 0U && peak > 0U ? 0 : 1;
}
