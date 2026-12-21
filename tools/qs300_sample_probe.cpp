#include "qs300/bundle.hpp"
#include "qs300/swp00_sample_stream.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

std::vector<std::string> split_pipe(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t begin = 0;
    for (;;) {
        const auto end = line.find('|', begin);
        if (end == std::string::npos) {
            fields.emplace_back(line.substr(begin));
            return fields;
        }
        fields.emplace_back(line.substr(begin, end - begin));
        begin = end + 1U;
    }
}

bool parse_number(const std::string& input, std::uint64_t& value) {
    try {
        std::size_t used = 0;
        value = std::stoull(input, &used, 0);
        return used == input.size();
    } catch (...) {
        return false;
    }
}

bool load_file(const std::string& path, std::vector<std::uint8_t>& bytes) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    file.seekg(0, std::ios::end);
    const auto length = file.tellg();
    if (length < 0) return false;
    bytes.resize(static_cast<std::size_t>(length));
    file.seekg(0, std::ios::beg);
    if (!bytes.empty()) file.read(reinterpret_cast<char*>(bytes.data()), length);
    return static_cast<bool>(file) || bytes.empty();
}

const char* format_name(const std::string& name) {
    if (name == "compressed8") return "compressed8";
    if (name == "pcm12") return "pcm12";
    if (name == "pcm8") return "pcm8";
    if (name == "pcm16") return "pcm16";
    return "unknown";
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: qs300_sample_probe <QS300-reference-bundle-directory>\n";
        return 2;
    }
    const std::string root = argv[1];
    const auto validation = qs300::inspect_reference_bundle(root);
    if (!validation.ok) {
        std::cerr << "Bundle validation failed: " << validation.error << '\n';
        return 1;
    }

    std::vector<std::uint8_t> wave;
    if (!load_file(root + "/wave1.bin", wave)) {
        std::cerr << "Cannot load wave1.bin\n";
        return 1;
    }
    std::ifstream samples(root + "/samples.psv");
    if (!samples) {
        std::cerr << "Cannot load samples.psv\n";
        return 1;
    }

    const std::array<std::string, 3> targets = {"compressed8", "pcm12", "pcm8"};
    std::unordered_map<std::string, bool> found;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(samples, line)) {
        ++line_number;
        if (line.empty() || line[0] == '#') continue;
        const auto fields = split_pipe(line);
        if (fields.size() != 11U) {
            std::cerr << "Malformed samples.psv record at line " << line_number << '\n';
            return 1;
        }
        const auto fmt = fields[7];
        bool requested = false;
        for (const auto& target : targets) {
            if (fmt == target && found.find(target) == found.end()) requested = true;
        }
        if (!requested) continue;

        std::uint64_t address{}, encoded_length{}, loop_anchor{}, pre_loop{}, loop_samples{}, format_control{};
        if (!parse_number(fields[2], address) || !parse_number(fields[3], encoded_length) ||
            !parse_number(fields[4], loop_anchor) || !parse_number(fields[5], pre_loop) ||
            !parse_number(fields[6], loop_samples) || !parse_number(fields[8], format_control)) {
            std::cerr << "Invalid numeric sample field at line " << line_number << '\n';
            return 1;
        }
        if (address > wave.size() || encoded_length > wave.size() - address ||
            loop_anchor > 0xFFFFFFU || pre_loop > 0xFFFFU || loop_samples > 0xFFFFU ||
            format_control > 0xFFU) {
            std::cerr << "Sample range/stream field outside supported bounds: " << fields[0] << '\n';
            return 1;
        }

        qs300::Swp00StreamConfig config;
        config.loop_anchor_address = static_cast<std::uint32_t>(loop_anchor);
        config.samples_before_loop = static_cast<std::uint16_t>(pre_loop);
        config.loop_samples = static_cast<std::uint16_t>(loop_samples);
        config.initial_phase = 0x8000;
        // A one-sample step is used as a deterministic probe rate. The voice
        // pitch translation is deliberately not inferred from the provisional
        // per-voice control profiles at this stage.
        config.pitch = 0x0800;
        config.format = static_cast<std::uint8_t>(format_control);

        qs300::Swp00SampleStream stream(config);
        stream.key_on();
        std::cout << fields[0] << " | " << format_name(fmt)
                  << " | start=0x" << std::hex << address
                  << " | loopAnchor=0x" << loop_anchor
                  << " | formatControl=0x" << format_control << std::dec
                  << " | first samples:";
        for (int i = 0; i < 8; ++i) {
            const auto result = stream.next(wave.data(), wave.size());
            if (!result) {
                std::cout << " [FAULT " << static_cast<int>(result.fault) << "]\n";
                return 1;
            }
            std::cout << ' ' << result.sample;
            if (result.ended) break;
        }
        std::cout << '\n';
        found.emplace(fmt, true);
        if (found.size() == targets.size()) break;
    }

    for (const auto& target : targets) {
        if (found.find(target) == found.end())
            std::cout << "No sample entry for " << target << " in this bundle.\n";
    }
    std::cout << "SWP00 also has a 16-bit PCM mode, but no 16-bit entries occur in this QS300 sample catalog.\n";
    std::cout << "Probe note: the stream decoder is exercised against the actual Wave ROM; pitch/voice register setup, envelopes, mixer, filters and MEG are not yet emulated.\n";
    return EXIT_SUCCESS;
}
