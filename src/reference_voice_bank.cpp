#include "qs300/reference_voice_bank.hpp"
#include "qs300/swp00_h8_effect_runtime.hpp"
#include "qs300/swp00_h8_meg_factory_voice_applier.hpp"
#include "qs300/swp00_h8_meg_family_b_selector1_applier.hpp"
#include "qs300/swp00_h8_pitch.hpp"

#include "qs300/bundle.hpp"
#include "qs300/crc32.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <system_error>
#include <utility>

namespace qs300 {

bool swp00_sample_address_matches(std::uint32_t data_address,
                                  std::uint32_t encoded_bytes,
                                  std::uint32_t loop_anchor_address,
                                  std::uint16_t samples_before_loop,
                                  std::uint8_t format_control,
                                  std::size_t wave_rom_bytes) noexcept {
    const auto data = static_cast<std::uint64_t>(data_address);
    const auto size = static_cast<std::uint64_t>(encoded_bytes);
    const auto loop = static_cast<std::uint64_t>(loop_anchor_address);
    const auto wave_size = static_cast<std::uint64_t>(wave_rom_bytes);
    if (size == 0U || data > wave_size || size > wave_size - data ||
        loop < data || loop >= data + size)
        return false;

    std::int64_t expected = 0;
    const auto pre = static_cast<std::int64_t>(samples_before_loop);
    switch ((format_control >> 6U) & 0x03U) {
    case 0U: { // PCM16: two bytes per sample.
        const auto byte_offset = pre * 2;
        if (loop < static_cast<std::uint64_t>(byte_offset))
            return false;
        expected = static_cast<std::int64_t>(loop - static_cast<std::uint64_t>(byte_offset));
        break;
    }
    case 1U: { // Packed PCM12: four-sample groups occupy six bytes.
        const auto group = -((pre + 3) / 4); // floor(-pre / 4)
        const auto lane = static_cast<std::uint32_t>((4 - (samples_before_loop & 3U)) & 3U);
        constexpr std::uint32_t lane_offset[4] = {0U, 0U, 2U, 4U};
        expected = static_cast<std::int64_t>(loop) + group * 6 +
                   static_cast<std::int64_t>(lane_offset[lane]);
        break;
    }
    case 2U: { // PCM8: one byte per sample.
        if (loop < static_cast<std::uint64_t>(pre))
            return false;
        expected = static_cast<std::int64_t>(loop - static_cast<std::uint64_t>(pre));
        break;
    }
    case 3U: { // Compressed8: first decoded pair uses one look-behind slot.
        if (pre == 0)
            expected = static_cast<std::int64_t>(loop);
        else {
            if (loop + 1U < static_cast<std::uint64_t>(pre))
                return false;
            expected = static_cast<std::int64_t>(loop + 1U -
                                                  static_cast<std::uint64_t>(pre));
        }
        break;
    }
    default:
        return false;
    }

    return expected >= 0 &&
           static_cast<std::uint64_t>(expected) == data;
}

namespace {

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1U);
}

std::vector<std::string> split_pipe(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (;;) {
        const auto end = line.find('|', start);
        if (end == std::string::npos) {
            fields.push_back(line.substr(start));
            return fields;
        }
        fields.push_back(line.substr(start, end - start));
        start = end + 1U;
    }
}

bool parse_unsigned(const std::string& input, std::uint64_t& value) {
    const auto text = trim(input);
    if (text.empty() || text.front() == '-')
        return false;
    try {
        std::size_t used = 0;
        value = std::stoull(text, &used, 0);
        return used == text.size();
    } catch (...) {
        return false;
    }
}

bool parse_signed(const std::string& input, std::int64_t& value) {
    const auto text = trim(input);
    if (text.empty())
        return false;
    try {
        std::size_t used = 0;
        value = std::stoll(text, &used, 0);
        return used == text.size();
    } catch (...) {
        return false;
    }
}

bool read_binary(const std::filesystem::path& path,
                 std::vector<std::uint8_t>& bytes,
                 std::string& error) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "Cannot open " + path.string();
        return false;
    }
    input.seekg(0, std::ios::end);
    const auto end = input.tellg();
    if (end < 0) {
        error = "Cannot determine file size: " + path.string();
        return false;
    }
    const auto size = static_cast<std::uint64_t>(static_cast<std::streamoff>(end));
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
        error = "File is too large: " + path.string();
        return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    input.seekg(0, std::ios::beg);
    if (!bytes.empty())
        input.read(reinterpret_cast<char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
    if (!input && !bytes.empty()) {
        error = "Failed reading " + path.string();
        bytes.clear();
        return false;
    }
    return true;
}

bool load_samples(const std::filesystem::path& path,
                  std::vector<ReferenceSample>& samples,
                  std::unordered_map<std::string, std::size_t>& indexes,
                  std::size_t wave_size,
                  std::string& error) {
    std::ifstream input(path);
    if (!input) {
        error = "Cannot open " + path.string();
        return false;
    }

    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        const auto cleaned = trim(line);
        if (cleaned.empty() || cleaned.front() == '#')
            continue;

        const auto fields = split_pipe(line);
        if (fields.size() != 11U) {
            error = "samples.psv line " + std::to_string(line_number) +
                    ": expected 11 fields";
            return false;
        }

        std::uint64_t data = 0, encoded = 0, loop_anchor = 0;
        std::uint64_t pre_loop = 0, loop_samples = 0, format_control = 0;
        if (!parse_unsigned(fields[2], data) ||
            !parse_unsigned(fields[3], encoded) ||
            !parse_unsigned(fields[4], loop_anchor) ||
            !parse_unsigned(fields[5], pre_loop) ||
            !parse_unsigned(fields[6], loop_samples) ||
            !parse_unsigned(fields[8], format_control) ||
            fields[0].empty() ||
            data > wave_size || encoded > wave_size - data ||
            loop_anchor >= wave_size || pre_loop > 0xFFFFU ||
            loop_samples > 0xFFFFU || format_control > 0xFFU) {
            error = "Invalid sample record or out-of-range sample span at samples.psv line " +
                    std::to_string(line_number);
            return false;
        }

        const auto format = trim(fields[7]);
        const auto mode = (format_control >> 6U) & 0x03U;
        const bool format_matches =
            (format == "pcm16" && mode == 0U) ||
            (format == "pcm12" && mode == 1U) ||
            (format == "pcm8" && mode == 2U) ||
            (format == "compressed8" && mode == 3U);
        if (!format_matches) {
            error = "Sample format label/control mismatch for " + trim(fields[0]);
            return false;
        }
        if (!swp00_sample_address_matches(static_cast<std::uint32_t>(data),
                                          static_cast<std::uint32_t>(encoded),
                                          static_cast<std::uint32_t>(loop_anchor),
                                          static_cast<std::uint16_t>(pre_loop),
                                          static_cast<std::uint8_t>(format_control),
                                          wave_size)) {
            error = "SWP00 dataAddress does not match the loop-anchor/pre-loop "
                    "addressing rule at samples.psv line " +
                    std::to_string(line_number);
            return false;
        }

        ReferenceSample sample;
        sample.id = trim(fields[0]);
        sample.data_address = static_cast<std::uint32_t>(data);
        sample.encoded_bytes = static_cast<std::uint32_t>(encoded);
        sample.loop_anchor_address = static_cast<std::uint32_t>(loop_anchor);
        sample.samples_before_loop = static_cast<std::uint16_t>(pre_loop);
        sample.loop_samples = static_cast<std::uint16_t>(loop_samples);
        sample.format_control = static_cast<std::uint8_t>(format_control);

        const auto index = samples.size();
        if (!indexes.emplace(sample.id, index).second) {
            error = "Duplicate sample id: " + sample.id;
            return false;
        }
        samples.push_back(std::move(sample));
    }
    return true;
}

bool load_zones(const std::filesystem::path& path,
                const std::unordered_map<std::string, std::size_t>& sample_indexes,
                std::unordered_map<std::uint32_t, std::vector<ReferenceVoiceZone>>& zones,
                std::unordered_map<std::uint32_t, std::string>& voice_names,
                std::size_t& zone_count,
                std::string& error) {
    std::ifstream input(path);
    if (!input) {
        error = "Cannot open " + path.string();
        return false;
    }

    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        const auto cleaned = trim(line);
        if (cleaned.empty() || cleaned.front() == '#')
            continue;

        const auto fields = split_pipe(line);
        if (fields.size() != 33U) {
            error = "voices.psv line " + std::to_string(line_number) +
                    ": expected 33 fields";
            return false;
        }

        std::uint64_t values[8]{};
        for (std::size_t i = 0; i < 8U; ++i) {
            if (!parse_unsigned(fields[i + 1U], values[i])) {
                error = "Invalid selector/key/velocity field at voices.psv line " +
                        std::to_string(line_number);
                return false;
            }
        }

        std::int64_t fine_tune = 0;
        std::uint64_t root_pitch = 0, element = 0;
        if (!parse_signed(fields[9], fine_tune) ||
            !parse_unsigned(fields[10], root_pitch) ||
            !parse_unsigned(fields[32], element) ||
            values[0] > 127U || values[1] > 127U ||
            values[2] < 1U || values[2] > 128U ||
            values[3] > values[4] || values[4] > 127U ||
            values[5] > values[6] || values[6] > 127U ||
            values[7] > 127U || fine_tune < -32768 || fine_tune > 32767 ||
            root_pitch > 0xFFFFU || element > 3U) {
            error = "Voice selector/zone outside supported bounds at voices.psv line " +
                    std::to_string(line_number);
            return false;
        }

        const auto sample_it = sample_indexes.find(trim(fields[11]));
        if (sample_it == sample_indexes.end()) {
            error = "Unknown sample id at voices.psv line " +
                    std::to_string(line_number) + ": " + trim(fields[11]);
            return false;
        }

        ReferenceVoiceZone zone;
        zone.id = trim(fields[0]);
        zone.bank_msb = static_cast<std::uint8_t>(values[0]);
        zone.bank_lsb = static_cast<std::uint8_t>(values[1]);
        zone.program = static_cast<std::uint8_t>(values[2]);
        zone.key_low = static_cast<std::uint8_t>(values[3]);
        zone.key_high = static_cast<std::uint8_t>(values[4]);
        zone.velocity_low = static_cast<std::uint8_t>(values[5]);
        zone.velocity_high = static_cast<std::uint8_t>(values[6]);
        zone.root_key = static_cast<std::uint8_t>(values[7]);
        zone.fine_tune_cents = static_cast<std::int16_t>(fine_tune);
        zone.root_pitch_word = static_cast<std::uint16_t>(root_pitch);
        zone.sample_index = sample_it->second;
        zone.element = static_cast<std::uint8_t>(element);

        for (std::size_t i = 0; i < zone.awm2_registers.size(); ++i) {
            std::uint64_t value = 0;
            if (!parse_unsigned(fields[16U + i], value) || value > 0xFFU) {
                error = "Invalid AWM2 register profile at voices.psv line " +
                        std::to_string(line_number);
                return false;
            }
            zone.awm2_registers[i] = static_cast<std::uint8_t>(value);
        }

        const auto key = (static_cast<std::uint32_t>(zone.bank_msb) << 16U) |
                         (static_cast<std::uint32_t>(zone.bank_lsb) << 8U) |
                         static_cast<std::uint32_t>(zone.program);
        constexpr const char* voicePrefix = "QS300 community voice ";
        const auto source = trim(fields[13]);
        if (source.rfind(voicePrefix, 0U) == 0U) {
            const auto nameStart = std::string(voicePrefix).size();
            const auto nameEnd = source.find(';', nameStart);
            const auto name = trim(source.substr(nameStart, nameEnd - nameStart));
            if (!name.empty())
                voice_names.emplace(key, name);
        }
        zones[key].push_back(std::move(zone));
        ++zone_count;
    }

    for (auto& pair : zones) {
        auto& entries = pair.second;
        std::sort(entries.begin(), entries.end(),
                  [](const ReferenceVoiceZone& left, const ReferenceVoiceZone& right) {
                      if (left.element != right.element)
                          return left.element < right.element;
                      if (left.key_low != right.key_low)
                          return left.key_low < right.key_low;
                      return left.velocity_low < right.velocity_low;
                  });
    }
    return true;
}

std::int32_t saturate_i32(std::int64_t value) noexcept {
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(
        value, std::numeric_limits<std::int32_t>::min(),
        std::numeric_limits<std::int32_t>::max()));
}

} // namespace

void ReferenceVoiceBank::clear() noexcept {
    m_ready = false;
    m_summary = {};
    m_wave_rom.clear();
    m_samples.clear();
    m_zones.clear();
    m_voice_names.clear();
}

std::uint32_t ReferenceVoiceBank::selector_key(std::uint8_t bank_msb,
                                                std::uint8_t bank_lsb,
                                                std::uint8_t program) noexcept {
    return (static_cast<std::uint32_t>(bank_msb) << 16U) |
           (static_cast<std::uint32_t>(bank_lsb) << 8U) |
           static_cast<std::uint32_t>(program);
}

bool ReferenceVoiceBank::load_directory(const std::filesystem::path& directory,
                                        std::string& error) {
    clear();
    error.clear();

    const auto validation = inspect_reference_bundle(directory);
    if (!validation.ok) {
        error = "RuntimeBundle validation failed: " + validation.error;
        return false;
    }

    std::vector<std::uint8_t> wave;
    if (!read_binary(directory / "wave1.bin", wave, error))
        return false;
    const auto wave_crc = crc32(wave);
    if (wave.size() != 4194304U || wave_crc != 0x4261C0BCU) {
        error = "RuntimeBundle Wave ROM does not match the QS300 4 MiB reference image";
        return false;
    }

    std::vector<ReferenceSample> samples;
    std::unordered_map<std::string, std::size_t> sample_indexes;
    if (!load_samples(directory / "samples.psv", samples, sample_indexes,
                      wave.size(), error))
        return false;

    std::unordered_map<std::uint32_t, std::vector<ReferenceVoiceZone>> zones;
    std::unordered_map<std::uint32_t, std::string> voice_names;
    std::size_t zone_count = 0;
    if (!load_zones(directory / "voices.psv", sample_indexes, zones,
                    voice_names, zone_count, error))
        return false;

    m_wave_rom = std::move(wave);
    m_samples = std::move(samples);
    m_zones = std::move(zones);
    m_voice_names = std::move(voice_names);
    m_summary.wave_rom_bytes = m_wave_rom.size();
    m_summary.wave_rom_crc32 = wave_crc;
    m_summary.sample_records = m_samples.size();
    m_summary.voice_zones = zone_count;
    m_summary.selectors = m_zones.size();
    m_ready = true;
    return true;
}

const ReferenceSample* ReferenceVoiceBank::sample(std::size_t index) const noexcept {
    return index < m_samples.size() ? &m_samples[index] : nullptr;
}

std::string ReferenceVoiceBank::program_name(std::uint8_t bank_msb,
                                             std::uint8_t bank_lsb,
                                             std::uint8_t program) const {
    const auto it = m_voice_names.find(selector_key(bank_msb, bank_lsb, program));
    return it != m_voice_names.end() ? it->second : std::string{};
}

std::size_t ReferenceVoiceBank::find_zones(
    std::uint8_t bank_msb, std::uint8_t bank_lsb, std::uint8_t program,
    std::uint8_t key, std::uint8_t velocity,
    std::array<const ReferenceVoiceZone*, 4>& matches) const noexcept {
    matches.fill(nullptr);
    if (!m_ready || program < 1U || program > 128U || velocity == 0U)
        return 0;

    const auto it = m_zones.find(selector_key(bank_msb, bank_lsb, program));
    if (it == m_zones.end())
        return 0;

    std::size_t count = 0;
    for (const auto& zone : it->second) {
        if (zone.key_low <= key && key <= zone.key_high &&
            zone.velocity_low <= velocity && velocity <= zone.velocity_high) {
            if (count < matches.size())
                matches[count] = &zone;
            ++count;
        }
    }
    return std::min(count, matches.size());
}

bool ReferenceVoiceRenderer::load_bundle(const std::filesystem::path& directory,
                                         std::string& error) {
    ReferenceVoiceBank candidate;
    if (!candidate.load_directory(directory, error)) {
        reset();
        m_bank.clear();
        m_factory_resolver.clear();
        m_factory_wave_rom.clear();
        return false;
    }
    reset();
    m_factory_resolver.clear();
    m_factory_wave_rom.clear();
    m_bank = std::move(candidate);
    return true;
}

bool ReferenceVoiceRenderer::load_factory_firmware(
    const FirmwareRomSet& firmware, std::string& error) {
    FactoryVoiceBank voices;
    Swp00WaveDirectory waves;
    if (!voices.load(firmware, error) || !waves.load(firmware, error))
        return false;
    return load_factory_bank(voices, waves, firmware.wave_rom(),
                             firmware.sub_cpu_rom(), error);
}

bool ReferenceVoiceRenderer::load_factory_bank(
    const FactoryVoiceBank& voices, const Swp00WaveDirectory& waves,
    const std::vector<std::uint8_t>& wave_rom, std::string& error) {
    error.clear();
    if (!voices.ready()) {
        error = "QS300 factory Voice bank is not ready";
        return false;
    }
    if (!waves.ready()) {
        error = "QS300 AWM2 Wave directory is not ready";
        return false;
    }
    if (wave_rom.size() != 0x400000U) {
        error = "QS300 factory SWP00 Wave ROM must be exactly 4 MiB";
        return false;
    }
    FactoryVoicePlaybackResolver candidate;
    if (!candidate.load(voices, waves, error))
        return false;

    std::array<std::array<Swp00VoiceCommonMegCommand,
        Swp00H8VoiceCommonMegCommandBuilder::kCommandCount>,128> common_commands{};
    std::array<std::uint8_t,128> chorus_to_reverb{};
    Swp00H8VoiceCommonMegCommandBuilder common_builder;
    for(std::size_t i=0;i<common_commands.size();++i) {
        const auto* voice=voices.voice(static_cast<std::uint8_t>(i+1U));
        if(voice==nullptr) {
            error="QS300 factory Voice bank is missing a Common MEG command source";
            return false;
        }
        if(!common_builder.build(*voice,common_commands[i],error))
            return false;
        chorus_to_reverb[i]=voice->chorus_to_reverb;
    }

    reset();
    m_bank.clear();
    m_factory_resolver = std::move(candidate);
    m_factory_wave_rom = wave_rom;
    m_factory_meg_profiles = {};
    m_factory_meg_aux_profiles = {};
    m_factory_send_attenuation.fill(0xFFU);
    m_factory_voice_common_meg_commands = common_commands;
    m_factory_chorus_to_reverb = chorus_to_reverb;
    m_factory_voice_common_meg_ready = true;
    m_factory_meg_profiles_ready = false;
    m_factory_meg_program = 0U;
    return true;
}

bool ReferenceVoiceRenderer::load_factory_bank(
    const FactoryVoiceBank& voices, const Swp00WaveDirectory& waves,
    const std::vector<std::uint8_t>& wave_rom,
    const std::vector<std::uint8_t>& normalized_sub_cpu,
    std::string& error) {
    if (normalized_sub_cpu.size() != 0x80000U) {
        error = "QS300 normalized SubCPU ROM must be exactly 512 KiB";
        return false;
    }

    std::array<Swp00MegRegisterFile, 128> profiles{};
    std::array<Swp00MegAuxiliaryParameters, 128> auxiliary_profiles{};
    std::array<std::uint8_t, 128> send_curve{};
    Swp00MegFirmwareLoader loader;
    Swp00H8MegFactoryVoiceApplier voice_common_applier;
    if (!voice_common_applier.load_normalized_subcpu(normalized_sub_cpu,error))
        return false;
    Swp00H8MegFamilyBSelector1Applier family_b_selector1_applier;
    if (!family_b_selector1_applier.load_normalized_subcpu(normalized_sub_cpu,error))
        return false;
    // Cold-start RAM defaults are zero. The applier also exposes the runtime
    // H8 state explicitly so a future panel/MIDI state bridge can replace them.
    const auto factory_power_on_state = voice_common_applier.power_on_runtime_state();
    bool first = true;
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        const auto* voice = voices.voice(static_cast<std::uint8_t>(i + 1U));
        if (voice == nullptr) {
            error = "QS300 factory Voice bank is missing a program slot";
            return false;
        }
        Swp00MegFirmwareImage image;
        if (!loader.load_normalized_subcpu(normalized_sub_cpu,
                                            voice->variation_type_msb,
                                            voice->variation_type_lsb,
                                            image, error))
            return false;
        profiles[i] = image.registers;
        Swp00H8FamilyBSelector1ApplyResult family_b_selector1_result{};
        if (!family_b_selector1_applier.apply(
                image,profiles[i],family_b_selector1_result,error))
            return false;
        Swp00H8MegFactoryVoiceApplyResult family_c_selector1_defaults{};
        if (!voice_common_applier.apply_family_c_selector1_default_pair(
                image.family_c_mode,image.family_c_selector,
                profiles[i],family_c_selector1_defaults,error))
            return false;
        Swp00H8MegFactoryVoiceApplyResult voice_common_result{};
        if (!voice_common_applier.apply_parameter9(
                *voice,image.family_c_mode,image.family_c_selector,
                factory_power_on_state,profiles[i],voice_common_result,error))
            return false;
        auxiliary_profiles[i] = image.auxiliary;
        if (first) {
            send_curve = image.send_attenuation;
            first = false;
        }
    }

    if (!load_factory_bank(voices, waves, wave_rom, error))
        return false;

    m_factory_meg_profiles = profiles;
    m_factory_meg_aux_profiles = auxiliary_profiles;
    m_factory_send_attenuation = send_curve;
    m_factory_meg_profiles_ready = true;

    // Select/load the current factory program immediately. This ensures the
    // H8-expanded constant words are in the live MEG processor before the
    // first Note On, rather than waiting for a later MIDI Program Change.
    set_program(m_bank_msb,m_bank_lsb,m_program);
    if (m_factory_meg_program != m_program) {
        error = "QS300 factory MEG profile could not be loaded into the live processor";
        m_factory_meg_profiles_ready = false;
        return false;
    }
    return true;
}

std::string ReferenceVoiceRenderer::program_name(std::uint8_t bank_msb,
                                                 std::uint8_t bank_lsb,
                                                 std::uint8_t program) const {
    if (m_factory_resolver.ready())
        return m_factory_resolver.voice_name(program);
    return m_bank.program_name(bank_msb, bank_lsb, program);
}


bool ReferenceVoiceRenderer::copy_active_factory_voice_common_meg_commands(
    std::array<Swp00VoiceCommonMegCommand,
               Swp00H8VoiceCommonMegCommandBuilder::kCommandCount>& commands,
    std::uint8_t& chorus_to_reverb) const noexcept {
    commands = {};
    chorus_to_reverb = 0U;
    if(!m_factory_resolver.ready() || !m_factory_voice_common_meg_ready ||
       m_program < 1U || m_program > 128U)
        return false;
    const auto index=static_cast<std::size_t>(m_program-1U);
    commands=m_factory_voice_common_meg_commands[index];
    chorus_to_reverb=m_factory_chorus_to_reverb[index];
    return true;
}

void ReferenceVoiceRenderer::set_program(std::uint8_t bank_msb,
                                         std::uint8_t bank_lsb,
                                         std::uint8_t program) noexcept {
    m_bank_msb = bank_msb;
    m_bank_lsb = bank_lsb;
    m_program = static_cast<std::uint8_t>(std::clamp<unsigned>(program, 1U, 128U));
    if (m_factory_resolver.ready() && m_factory_meg_profiles_ready &&
        m_factory_meg_program != m_program) {
        const auto& profile =
            m_factory_meg_profiles[static_cast<std::size_t>(m_program - 1U)];
        if (m_meg.load_registers(profile)) {
            m_active_meg_registers = profile;
            m_factory_meg_program = m_program;
        }
    }
}

bool ReferenceVoiceRenderer::load_meg_registers(
    const Swp00MegRegisterFile& registers) noexcept {
    if (!m_meg.load_registers(registers))
        return false;
    m_active_meg_registers = registers;
    return true;
}

bool ReferenceVoiceRenderer::copy_active_meg_registers(
    Swp00MegRegisterFile& registers) const noexcept {
    if (!m_meg.configured()) {
        registers.reset();
        return false;
    }
    registers = m_active_meg_registers;
    return true;
}

bool ReferenceVoiceRenderer::update_meg_registers(
    const Swp00MegRegisterFile& registers) noexcept {
    if (!m_meg.update_registers(registers))
        return false;
    m_active_meg_registers = registers;
    return true;
}

bool ReferenceVoiceRenderer::apply_part_meg_effect_shadow(
    const Swp00H8PartMegEffectRefresh& refresh,
    const Swp00H8PartMegEffectShadow& shadow,
    Swp00H8PartMegEffectRegisterWriteResult& result,
    std::string& error) noexcept {
    result={};
    error.clear();
    Swp00MegRegisterFile candidate;
    if(!copy_active_meg_registers(candidate)) {
        error="QS300 active MEG register image is not configured";
        return false;
    }
    if(!refresh.write_all_registers(shadow,candidate,result,error))
        return false;
    if(result.skipped_not_updated)
        return true;
    if(!update_meg_registers(candidate)) {
        result={};
        error="QS300 live MEG processor rejected the refreshed register image";
        return false;
    }
    return true;
}

bool ReferenceVoiceRenderer::apply_part_meg_reverb_shadow(
    const Swp00H8PartMegEffectRefresh& refresh,
    const Swp00H8PartMegEffectShadow& shadow,
    Swp00H8PartMegEffectRegisterWriteResult& result,
    std::string& error) noexcept {
    result={};
    error.clear();
    Swp00MegRegisterFile candidate;
    if(!copy_active_meg_registers(candidate)) {
        error="QS300 active MEG register image is not configured";
        return false;
    }
    if(!refresh.write_reverb_registers(shadow,candidate,result,error))
        return false;
    if(result.skipped_not_updated)
        return true;
    if(!update_meg_registers(candidate)) {
        result={};
        error="QS300 live MEG processor rejected the Reverb register image";
        return false;
    }
    return true;
}

bool ReferenceVoiceRenderer::apply_part_meg_chorus_shadow(
    const Swp00H8PartMegEffectRefresh& refresh,
    const Swp00H8PartMegEffectShadow& shadow,
    Swp00H8PartMegEffectRegisterWriteResult& result,
    std::string& error) noexcept {
    result={};
    error.clear();
    Swp00MegRegisterFile candidate;
    if(!copy_active_meg_registers(candidate)) {
        error="QS300 active MEG register image is not configured";
        return false;
    }
    if(!refresh.write_chorus_registers(shadow,candidate,result,error))
        return false;
    if(result.skipped_not_updated)
        return true;
    if(!update_meg_registers(candidate)) {
        result={};
        error="QS300 live MEG processor rejected the Chorus register image";
        return false;
    }
    return true;
}

bool ReferenceVoiceRenderer::apply_h8_part_meg_refresh(
    const Swp00H8PartMegSelectorResolver& selector_resolver,
    Swp00H8PartMegSelectorInputs& selector_input,
    const Swp00H8PartMegEffectRefresh& refresh,
    Swp00H8PartMegSelectorResult& selector_result,
    Swp00H8PartMegEffectShadow& shadow,
    Swp00H8PartMegEffectRegisterWriteResult& write_result,
    bool& refresh_applied,
    std::string& error) noexcept {
    selector_result={};
    shadow={};
    write_result={};
    refresh_applied=false;
    error.clear();

    if(!selector_resolver.resolve(selector_input,selector_result,error))
        return false;
    if(selector_result.part_state_offset_102_written)
        selector_input.part_state[0x102U]=selector_result.part_state_offset_102_value;
    if(selector_result.part_state_offset_11E_written)
        selector_input.part_state[0x11EU]=selector_result.part_state_offset_11E_value;
    if(!selector_result.selector_60034B_written ||
       !selector_result.selector_60034C_setter_called)
        return true;

    Swp00H8PartMegEffectInputs effect_inputs{};
    bool refresh_requested=false;
    if(!selector_resolver.make_effect_refresh_inputs(
            selector_input,selector_result,effect_inputs,
            refresh_requested,error))
        return false;
    if(!refresh_requested)
        return true;
    if(!refresh.refresh_all(effect_inputs,shadow,error))
        return false;
    if(!shadow.updated)
        return true;
    if(!apply_part_meg_effect_shadow(refresh,shadow,write_result,error))
        return false;
    refresh_applied=write_result.words_written==6U;
    return true;
}

bool ReferenceVoiceRenderer::apply_h8_part_meg_refresh_for_midi_part(
    const Swp00PartStateSlotMap& slot_map,
    Swp00H8PartStateSnapshot& part_state_snapshot,
    std::uint8_t midi_status,
    std::uint8_t routing_tag,
    const Swp00H8PartMegSelectorInputs& runtime_context,
    const Swp00H8PartMegSelectorResolver& selector_resolver,
    const Swp00H8PartMegEffectRefresh& refresh,
    Swp00PartStateSlotSelection& selection,
    Swp00H8PartMegSelectorResult& selector_result,
    Swp00H8PartMegEffectShadow& shadow,
    Swp00H8PartMegEffectRegisterWriteResult& write_result,
    bool& refresh_applied,
    std::string& error) noexcept {
    selection={};
    selector_result={};
    shadow={};
    write_result={};
    refresh_applied=false;
    error.clear();

    if(!part_state_snapshot.ready) {
        error="QS300 active H8 PartState snapshot is not loaded";
        return false;
    }
    if(!slot_map.ready()) {
        error="QS300 H8 PartState slot map is not loaded";
        return false;
    }
    if(!slot_map.resolve(midi_status,routing_tag,selection)) {
        error="QS300 MIDI/routing tag did not resolve an active PartState slot";
        return false;
    }
    if(static_cast<std::size_t>(selection.slot_index)>=part_state_snapshot.records.size() ||
       selection.state_address!=Swp00PartStateSlotMap::state_address(selection.slot_index)) {
        selection={};
        error="QS300 H8 PartState slot selection is outside the supplied snapshot";
        return false;
    }

    auto selector_input=runtime_context;
    selector_input.part_state=part_state_snapshot.records[selection.slot_index];
    if(!apply_h8_part_meg_refresh(
            selector_resolver,selector_input,refresh,selector_result,shadow,
            write_result,refresh_applied,error))
        return false;

    // H8 writes +0x102/+0x11E even when the selected setter is blocked by
    // 0x600344. Retain those writes in the authoritative 32-slot snapshot.
    part_state_snapshot.records[selection.slot_index]=selector_input.part_state;
    return true;
}

bool ReferenceVoiceRenderer::apply_h8_part_meg_refresh_for_midi_part(
    Swp00H8EffectRuntime& h8_runtime,
    std::uint8_t midi_status,
    std::uint8_t routing_tag,
    const Swp00H8PartMegSelectorInputs& runtime_context,
    const Swp00H8PartMegSelectorResolver& selector_resolver,
    const Swp00H8PartMegEffectRefresh& refresh,
    Swp00PartStateSlotSelection& selection,
    Swp00H8PartMegSelectorResult& selector_result,
    Swp00H8PartMegEffectShadow& shadow,
    Swp00H8PartMegEffectRegisterWriteResult& write_result,
    bool& refresh_applied,
    std::string& error) noexcept {
    selection={};
    selector_result={};
    shadow={};
    write_result={};
    refresh_applied=false;
    error.clear();

    if(!h8_runtime.has_part_state_snapshot()) {
        error="QS300 H8 effect runtime needs firmware and an imported PartState snapshot";
        return false;
    }

    Swp00H8PartStateSnapshot snapshot{};
    if(!h8_runtime.copy_part_state_snapshot(snapshot,error))
        return false;

    if(!apply_h8_part_meg_refresh_for_midi_part(
            h8_runtime.part_state_slot_map(),snapshot,midi_status,routing_tag,
            runtime_context,selector_resolver,refresh,selection,selector_result,
            shadow,write_result,refresh_applied,error))
        return false;

    // Keep the H8 runtime authoritative after the renderer has consumed the
    // selected record. load_part_state_snapshot preserves all 0x120 bytes,
    // including the two selector side effects beyond the effect-state block.
    if(!h8_runtime.load_part_state_snapshot(snapshot,error)) {
        error="QS300 H8 effect runtime rejected its refreshed PartState snapshot: "+error;
        return false;
    }
    return true;
}

bool ReferenceVoiceRenderer::apply_h8_part_meg_refresh_all(
    const Swp00H8PartMegSelectorResolver& selector_resolver,
    std::array<Swp00H8PartMegSelectorInputs,kH8PartMegContextCount>& contexts,
    const Swp00H8PartMegEffectRefresh& refresh,
    std::array<Swp00H8PartMegSelectorResult,kH8PartMegContextCount>& selector_results,
    std::array<Swp00H8PartMegEffectShadow,kH8PartMegContextCount>& shadows,
    std::array<Swp00H8PartMegEffectRegisterWriteResult,kH8PartMegContextCount>& write_results,
    std::size_t& refreshes_applied,
    std::string& error) noexcept {
    selector_results={};
    shadows={};
    write_results={};
    refreshes_applied=0U;
    error.clear();
    if(!m_meg.configured()) {
        error="QS300 active MEG processor is not configured";
        return false;
    }

    std::array<bool,kH8PartMegContextCount> refresh_requested{};

    // H8 0x11488 performs a 32-slot prepass in ascending PartState address
    // order. Validate every supplied 0x120 record/descriptor and calculate all
    // candidate shadows before changing the live register image.
    for(std::size_t i=0;i<kH8PartMegContextCount;++i) {
        if(!selector_resolver.resolve(contexts[i],selector_results[i],error)) {
            error="QS300 H8 Part-MEG context "+std::to_string(i)+": "+error;
            return false;
        }
        if(!selector_results[i].selector_60034B_written ||
           !selector_results[i].selector_60034C_setter_called)
            continue;

        Swp00H8PartMegEffectInputs effect_inputs{};
        if(!selector_resolver.make_effect_refresh_inputs(
                contexts[i],selector_results[i],effect_inputs,
                refresh_requested[i],error)) {
            error="QS300 H8 Part-MEG context "+std::to_string(i)+": "+error;
            return false;
        }
        if(refresh_requested[i] &&
           !refresh.refresh_all(effect_inputs,shadows[i],error)) {
            error="QS300 H8 Part-MEG context "+std::to_string(i)+": "+error;
            return false;
        }
    }

    // Commit in the same order as H8's 0x60C5AE + index*0x120 loop. The
    // per-context +0x102 side effect is applied even when the selected setter
    // declines its 0x34C write because the busy gate is closed.
    for(std::size_t i=0;i<kH8PartMegContextCount;++i) {
        if(selector_results[i].part_state_offset_102_written)
            contexts[i].part_state[0x102U]=selector_results[i].part_state_offset_102_value;
        if(selector_results[i].part_state_offset_11E_written)
            contexts[i].part_state[0x11EU]=selector_results[i].part_state_offset_11E_value;
        if(!refresh_requested[i])
            continue;
        if(!apply_part_meg_effect_shadow(
                refresh,shadows[i],write_results[i],error)) {
            error="QS300 H8 Part-MEG context "+std::to_string(i)+": "+error;
            return false;
        }
        if(write_results[i].words_written==6U)
            ++refreshes_applied;
    }
    return true;
}

bool ReferenceVoiceRenderer::apply_h8_global_meg_selector_refresh_all(
    const Swp00H8GlobalMegSelectorResolver& global_resolver,
    const Swp00H8GlobalMegSelectorInputs& global_input,
    const Swp00H8PartMegSelectorResolver& selector_resolver,
    std::array<Swp00H8PartMegSelectorInputs,kH8PartMegContextCount>& contexts,
    const Swp00H8PartMegEffectRefresh& refresh,
    Swp00H8GlobalMegSelectorResult& global_result,
    std::array<Swp00H8PartMegSelectorResult,kH8PartMegContextCount>& selector_results,
    std::array<Swp00H8PartMegEffectShadow,kH8PartMegContextCount>& shadows,
    std::array<Swp00H8PartMegEffectRegisterWriteResult,kH8PartMegContextCount>& write_results,
    std::size_t& refreshes_applied,
    bool& context_loop_entered,
    std::string& error) noexcept {
    global_result={};
    selector_results={};
    shadows={};
    write_results={};
    refreshes_applied=0U;
    context_loop_entered=false;
    error.clear();

    if(!global_resolver.resolve(global_input,global_result,error))
        return false;

    // 0x60FDBA is a global H8 RAM byte, shared by all 32 calls into
    // 0x114D8. Mirror the same resolved value into every supplied context.
    for(auto& context:contexts)
        context.global_selector_60FDBA=global_result.selector_60FDBA;

    if(!global_result.refresh_all_32_part_contexts)
        return true;

    context_loop_entered=true;
    return apply_h8_part_meg_refresh_all(
        selector_resolver,contexts,refresh,selector_results,shadows,
        write_results,refreshes_applied,error);
}

std::array<std::uint8_t, 16> ReferenceVoiceRenderer::apply_control_overrides(
    const std::array<std::uint8_t, 16>& base,
    std::uint8_t cutoff, std::uint8_t resonance,
    std::uint8_t attack) noexcept {
    auto registers = base;
    cutoff = std::min<std::uint8_t>(cutoff, 127U);
    resonance = std::min<std::uint8_t>(resonance, 127U);
    attack = std::min<std::uint8_t>(attack, 127U);
    const auto cutoff_code = static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(cutoff) * 0x07FFU + 63U) / 127U);
    const auto resonance_code = static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(127U - resonance) * 31U + 63U) / 127U);
    const auto filter_info = static_cast<std::uint16_t>(
        (resonance_code << 11U) | cutoff_code);

    // 0x20/0x21 are the filter Q/cutoff word. The reference profile's
    // 0x27FF baseline is preserved by the editor's initial controls.
    registers[0] = static_cast<std::uint8_t>(filter_info >> 8U);
    registers[1] = static_cast<std::uint8_t>(filter_info & 0xFFU);

    // 0x26/0x27 are attack speed and starting attenuation. A larger editor
    // Attack value makes the ramp longer by slowing it and raising its start.
    // Release is a separate key-off write to 0x28/0x29, not part of this profile.
    registers[6] = static_cast<std::uint8_t>(0x80U | (127U - attack));
    registers[7] = static_cast<std::uint8_t>(
        (static_cast<std::uint32_t>(attack) * 255U + 63U) / 127U);
    return registers;
}

std::uint8_t ReferenceVoiceRenderer::release_speed_register(std::uint8_t release) noexcept {
    release = std::min<std::uint8_t>(release, 127U);
    const auto speed = (static_cast<std::uint32_t>(127U - release) * 31U + 63U) / 127U;
    return static_cast<std::uint8_t>(0xE0U + speed);
}

void ReferenceVoiceRenderer::set_controls(std::uint8_t cutoff,
                                          std::uint8_t resonance,
                                          std::uint8_t attack,
                                          std::uint8_t release) noexcept {
    cutoff = std::min<std::uint8_t>(cutoff, 127U);
    resonance = std::min<std::uint8_t>(resonance, 127U);
    attack = std::min<std::uint8_t>(attack, 127U);
    release = std::min<std::uint8_t>(release, 127U);
    if (cutoff == m_cutoff && resonance == m_resonance &&
        attack == m_attack && release == m_release)
        return;

    m_cutoff = cutoff;
    m_resonance = resonance;
    m_attack = attack;
    m_release = release;

    const auto control_registers = apply_control_overrides(
        {}, m_cutoff, m_resonance, m_attack);
    for (auto& slot : m_slots) {
        if (!slot.runtime.active())
            continue;
        (void)slot.runtime.write_register(0x20U, control_registers[0]);
        (void)slot.runtime.write_register(0x21U, control_registers[1]);
        (void)slot.runtime.write_register(0x26U, control_registers[6]);
        (void)slot.runtime.write_register(0x27U, control_registers[7]);
    }
}

std::uint16_t ReferenceVoiceRenderer::transpose_pitch_word(
    std::uint16_t root_pitch_word, double cents) noexcept {
    const auto signed_word = static_cast<std::int16_t>(root_pitch_word);
    auto exponent = static_cast<int>(signed_word >> 12);
    auto mantissa = static_cast<double>(root_pitch_word & 0x0FFFU);
    if (mantissa < 1.0)
        mantissa = 2048.0;

    const auto factor = std::exp2(std::clamp(cents, -9600.0, 9600.0) / 1200.0);
    auto scaled = mantissa * factor;
    while (scaled > 2048.0 && exponent < 7) {
        scaled *= 0.5;
        ++exponent;
    }
    while (scaled <= 1024.0 && exponent > -8) {
        scaled *= 2.0;
        --exponent;
    }

    exponent = std::clamp(exponent, -8, 7);
    const auto normalized_mantissa = static_cast<std::uint16_t>(
        std::clamp<long long>(std::llround(scaled), 0x0400LL, 0x0800LL));
    const auto exponent_bits = static_cast<std::uint16_t>(
        static_cast<unsigned>(exponent) & 0x0FU);
    return static_cast<std::uint16_t>((exponent_bits << 12U) | normalized_mantissa);
}

// QS300 firmware stores one mantissa coefficient per cent across a 1-octave curve.
// Keep the extracted ROM words in the renderer instead of substituting a generic table.
bool ReferenceVoiceRenderer::load_firmware_pitch_curve(
    const std::vector<std::uint8_t>& normalized_sub_cpu, std::string& error) {
    constexpr std::size_t table_address = 0x2D99AU;
    constexpr std::size_t entry_count = 1201U;
    constexpr std::size_t table_bytes = entry_count * 2U;
    constexpr std::size_t expected_rom_size = 0x80000U;

    m_firmware_pitch_curve_ready = false;
    m_firmware_pitch_curve.fill(0U);
    error.clear();
    if (normalized_sub_cpu.size() != expected_rom_size) {
        error = "QS300 normalized SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    if (table_address + table_bytes > normalized_sub_cpu.size()) {
        error = "QS300 pitch curve is outside the normalized SubCPU ROM";
        return false;
    }

    std::array<std::uint16_t, entry_count> candidate{};
    for (std::size_t i = 0; i < entry_count; ++i) {
        const auto offset = table_address + i * 2U;
        const auto value = static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(normalized_sub_cpu[offset]) << 8U) |
            static_cast<std::uint16_t>(normalized_sub_cpu[offset + 1U]));
        const auto expected = static_cast<std::uint16_t>(std::llround(
            2048.0 * std::exp2(-static_cast<double>(i) / 1200.0)));
        if (value != expected || value < 0x0400U || value > 0x0800U ||
            (i != 0U && value > candidate[i - 1U])) {
            error = "QS300 pitch curve failed validation at entry " + std::to_string(i);
            return false;
        }
        candidate[i] = value;
    }
    if (candidate.front() != 0x0800U || candidate.back() != 0x0400U) {
        error = "QS300 pitch curve endpoint validation failed";
        return false;
    }

    m_firmware_pitch_curve = candidate;
    m_firmware_pitch_curve_ready = true;
    return true;
}

std::uint16_t ReferenceVoiceRenderer::transpose_pitch_word_from_firmware(
    std::uint16_t root_pitch_word, double cents) const noexcept {
    if (!m_firmware_pitch_curve_ready)
        return transpose_pitch_word(root_pitch_word, cents);
    if (!std::isfinite(cents))
        return root_pitch_word;

    const auto bounded_cents = std::clamp(cents, -9600.0, 9600.0);
    const auto octave_shift = static_cast<int>(std::ceil(bounded_cents / 1200.0));
    const auto curve_cents = std::clamp(
        static_cast<double>(octave_shift) * 1200.0 - bounded_cents, 0.0, 1200.0);
    const auto lower_index = static_cast<std::size_t>(std::floor(curve_cents));
    const auto fraction = curve_cents - static_cast<double>(lower_index);
    const auto upper_index = std::min<std::size_t>(lower_index + 1U, 1200U);
    const auto lower = static_cast<double>(m_firmware_pitch_curve[lower_index]);
    const auto upper = static_cast<double>(m_firmware_pitch_curve[upper_index]);
    const auto curve_value = lower + (upper - lower) * fraction;

    auto exponent = static_cast<int>((root_pitch_word >> 12U) & 0x0FU);
    if ((exponent & 0x08) != 0)
        exponent -= 16;
    auto mantissa = static_cast<double>(root_pitch_word & 0x0FFFU);
    if (mantissa < 1.0)
        mantissa = 2048.0;

    auto scaled = mantissa * curve_value / 2048.0;
    exponent += octave_shift;
    while (scaled > 2048.0 && exponent < 7) {
        scaled *= 0.5;
        ++exponent;
    }
    while (scaled <= 1024.0 && exponent > -8) {
        scaled *= 2.0;
        --exponent;
    }

    exponent = std::clamp(exponent, -8, 7);
    const auto normalized_mantissa = static_cast<std::uint16_t>(
        std::clamp<long long>(std::llround(scaled), 0x0400LL, 0x0800LL));
    const auto exponent_bits = static_cast<std::uint16_t>(
        static_cast<unsigned>(exponent) & 0x0FU);
    return static_cast<std::uint16_t>((exponent_bits << 12U) | normalized_mantissa);
}

ReferenceVoiceRenderer::ReferenceVoiceRenderer() noexcept {
    m_pitch_bend_sensitivity.fill(2U);
    m_pitch_wheel.fill(0x2000U);
}

ReferenceVoiceRenderer::VoiceSlot& ReferenceVoiceRenderer::allocate_slot() noexcept {
    for (auto& slot : m_slots) {
        if (!slot.runtime.active())
            return slot;
    }

    auto* oldest = &m_slots.front();
    for (auto& slot : m_slots) {
        if (slot.age < oldest->age)
            oldest = &slot;
    }
    oldest->runtime.trigger_release();
    return *oldest;
}

std::size_t ReferenceVoiceRenderer::note_on(std::uint8_t midi_channel,
                                             std::uint8_t key,
                                             std::uint8_t velocity,
                                             double sample_rate) noexcept {
    return note_on_internal(midi_channel,key,velocity,sample_rate,nullptr);
}

std::size_t ReferenceVoiceRenderer::note_on_with_effect_sends(
    std::uint8_t midi_channel,std::uint8_t key,std::uint8_t velocity,
    double sample_rate,const Swp00H8EffectSendOutput& effect_sends) noexcept {
    return note_on_internal(midi_channel,key,velocity,sample_rate,&effect_sends);
}

std::size_t ReferenceVoiceRenderer::note_on_internal(
    std::uint8_t midi_channel,std::uint8_t key,std::uint8_t velocity,
    double sample_rate,const Swp00H8EffectSendOutput* effect_sends) noexcept {
    if (m_factory_resolver.ready())
        return factory_note_on(midi_channel,key,velocity,sample_rate,effect_sends);
    if (!m_bank.ready() || velocity == 0U || midi_channel >= 16U)
        return 0;

    std::array<const ReferenceVoiceZone*, 4> matches{};
    const auto count = m_bank.find_zones(m_bank_msb, m_bank_lsb, m_program,
                                         key, velocity, matches);
    std::size_t started = 0;

    const auto rate = (std::isfinite(sample_rate) && sample_rate > 1.0)
        ? sample_rate : 44100.0;
    const auto rate_cents = 1200.0 * std::log2(44100.0 / rate);

    for (std::size_t i = 0; i < count; ++i) {
        const auto* zone = matches[i];
        if (zone == nullptr)
            continue;
        const auto* sample_info = m_bank.sample(zone->sample_index);
        if (sample_info == nullptr)
            continue;

        auto& slot = allocate_slot();
        Swp00StreamConfig stream;
        stream.loop_anchor_address = sample_info->loop_anchor_address;
        stream.samples_before_loop = sample_info->samples_before_loop;
        stream.loop_samples = sample_info->loop_samples;
        stream.initial_phase = 0x8000U;

        const auto note_cents = (static_cast<int>(key) -
                                 static_cast<int>(zone->root_key)) * 100.0;
        const auto cents = note_cents +
                           static_cast<double>(zone->fine_tune_cents) +
                           rate_cents;
        const auto bend_cents = swp00_h8_pitch_bend_cents(
            swp00_h8_pitch_bend_sensitivity_code(m_pitch_bend_sensitivity[midi_channel]),
            m_pitch_wheel[midi_channel]);
        stream.pitch = transpose_pitch_word_from_firmware(
            zone->root_pitch_word, cents + static_cast<double>(bend_cents));
        stream.format = sample_info->format_control;

        auto registers = apply_control_overrides(
            zone->awm2_registers, m_cutoff, m_resonance, m_attack);
        if(effect_sends!=nullptr) {
            registers[10]=effect_sends->reverb_attenuation;
            registers[11]=effect_sends->dry_attenuation;
            registers[12]=effect_sends->chorus_attenuation;
            registers[13]=effect_sends->variation_attenuation;
        }
        slot.runtime.configure(stream, registers);
        slot.runtime.key_on();
        slot.age = ++m_age_counter;
        slot.midi_channel = midi_channel;
        slot.midi_note = key;
        slot.base_pitch_word = zone->root_pitch_word;
        slot.base_cents = cents;
        slot.key_down = true;
        slot.sustain_held = false;
        ++started;
    }
    return started;
}


std::array<std::uint8_t, 16> ReferenceVoiceRenderer::factory_element_registers(
    const FactoryVoiceNotePlan& voice,
    const FactoryVoiceElement& element) noexcept {
    // This is the first audible factory-Element register translation. The
    // sample descriptor, key split, root key and detune are ROM-derived and
    // exact; full Yamaha PEG/FEG/key-scaling -> SWP00 conversion remains open.
    std::array<std::uint8_t, 16> registers{};

    const auto cutoff = std::min<std::uint8_t>(element.filter_cutoff, 127U);
    const auto resonance = std::min<std::uint8_t>(element.filter_resonance, 127U);
    const auto cutoff_code = static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(cutoff) * 0x07FFU + 63U) / 127U);
    const auto resonance_code = static_cast<std::uint16_t>(
        ((127U - resonance) * 31U + 63U) / 127U);
    const auto filter_info = static_cast<std::uint16_t>(
        (resonance_code << 11U) | cutoff_code);
    registers[0] = static_cast<std::uint8_t>(filter_info >> 8U);
    registers[1] = static_cast<std::uint8_t>(filter_info & 0xFFU);

    registers[2] = 0U; // no unverified FEG-to-filter sweep conversion
    registers[3] = static_cast<std::uint8_t>(
        ((element.lfo_fmd & 0x07U) << 5U) | (element.lfo_amd & 0x1FU));
    registers[4] = (element.lfo_amd == 0U && element.lfo_pmd == 0U)
        ? 0x80U : static_cast<std::uint8_t>(element.lfo_speed & 0x7FU);
    registers[5] = static_cast<std::uint8_t>(element.lfo_pmd & 0x7FU);

    registers[6] = static_cast<std::uint8_t>(
        0x80U | (127U - std::min<std::uint8_t>(element.aeg_attack_rate, 127U)));
    registers[7] = 0U;
    registers[8] = static_cast<std::uint8_t>(
        std::min<std::uint8_t>(element.aeg_decay2_rate, 127U));
    registers[9] = static_cast<std::uint8_t>(
        std::min<std::uint8_t>(element.aeg_decay2_level, 127U));

    // A ROM-backed per-program MEG image is loaded. Exact per-note H8 wet-send
    // expansion still depends on the selected sample record and is a separate stage.
    registers[10] = 0xFFU; // reverb
    registers[11] = 0x00U; // dry
    registers[12] = 0xFFU; // chorus
    registers[13] = 0xFFU; // variation

    const auto voice_level = std::min<std::uint8_t>(voice.voice_level, 127U);
    const auto element_level = std::min<std::uint8_t>(element.element_level, 127U);
    const auto effective_level = static_cast<std::uint32_t>(voice_level) *
                                 static_cast<std::uint32_t>(element_level) / 127U;
    const auto attenuation = ((127U - effective_level) * 255U + 63U) / 127U;
    registers[14] = static_cast<std::uint8_t>(attenuation);
    registers[15] = 0x40U; // safe centered pan until Yamaha pan-law conversion is verified
    return registers;
}

std::size_t ReferenceVoiceRenderer::factory_note_on(
    std::uint8_t midi_channel, std::uint8_t key, std::uint8_t velocity,
    double sample_rate,const Swp00H8EffectSendOutput* effect_sends) noexcept {
    if (!m_factory_resolver.ready() || velocity == 0U || midi_channel >= 16U)
        return 0U;

    FactoryVoiceNotePlan plan;
    std::string error;
    if (!m_factory_resolver.resolve(m_program, key, velocity, plan, error))
        return 0U;

    const auto rate = (std::isfinite(sample_rate) && sample_rate > 1.0)
        ? sample_rate : 44100.0;
    const auto rate_cents = 1200.0 * std::log2(44100.0 / rate);
    const auto bend_cents = static_cast<double>(swp00_h8_pitch_bend_cents(
        swp00_h8_pitch_bend_sensitivity_code(m_pitch_bend_sensitivity[midi_channel]),
        m_pitch_wheel[midi_channel]));

    std::size_t started = 0U;
    for (std::size_t i = 0; i < plan.element_count; ++i) {
        const auto& element_plan = plan.elements[i];
        auto stream = element_plan.make_stream_config(0x0800U);
        const auto cents = static_cast<double>(
            element_plan.pitch_cents_from_sample_root(key) +
            static_cast<std::int32_t>(element_plan.element.note_shift) * 100) +
            rate_cents;
        stream.pitch = transpose_pitch_word_from_firmware(
            0x0800U, cents + bend_cents);

        auto registers = factory_element_registers(plan, element_plan.element);
        if (m_factory_meg_profiles_ready) {
            registers[10] = m_factory_send_attenuation[plan.reverb_send];
            registers[12] = m_factory_send_attenuation[plan.chorus_send];
        }
        if(effect_sends!=nullptr) {
            registers[10]=effect_sends->reverb_attenuation;
            registers[11]=effect_sends->dry_attenuation;
            registers[12]=effect_sends->chorus_attenuation;
            registers[13]=effect_sends->variation_attenuation;
        }
        registers = apply_control_overrides(registers, m_cutoff, m_resonance, m_attack);

        auto& slot = allocate_slot();
        slot.runtime.configure(stream, registers);
        slot.runtime.key_on();
        slot.age = ++m_age_counter;
        slot.midi_channel = midi_channel;
        slot.midi_note = key;
        slot.base_pitch_word = 0x0800U;
        slot.base_cents = cents;
        slot.key_down = true;
        slot.sustain_held = false;
        ++started;
    }
    return started;
}

void ReferenceVoiceRenderer::set_pitch_bend(std::uint8_t midi_channel,
                                                   std::uint16_t value) noexcept {
    if (midi_channel >= m_pitch_wheel.size())
        return;
    m_pitch_wheel[midi_channel] = static_cast<std::uint16_t>(
        value > 0x3FFFU ? 0x3FFFU : value);
    update_channel_pitch_bend(midi_channel);
}

void ReferenceVoiceRenderer::set_pitch_bend_sensitivity(
    std::uint8_t midi_channel, std::uint8_t semitones) noexcept {
    if (midi_channel >= m_pitch_bend_sensitivity.size())
        return;
    m_pitch_bend_sensitivity[midi_channel] =
        static_cast<std::uint8_t>(std::min<unsigned>(semitones, 24U));
    update_channel_pitch_bend(midi_channel);
}

void ReferenceVoiceRenderer::update_channel_pitch_bend(
    std::uint8_t midi_channel) noexcept {
    const auto bend_cents = static_cast<double>(swp00_h8_pitch_bend_cents(
        swp00_h8_pitch_bend_sensitivity_code(m_pitch_bend_sensitivity[midi_channel]),
        m_pitch_wheel[midi_channel]));
    for (auto& slot : m_slots) {
        if (!slot.runtime.active() || slot.midi_channel != midi_channel)
            continue;
        const auto pitch = transpose_pitch_word_from_firmware(
            slot.base_pitch_word, slot.base_cents + bend_cents);
        slot.runtime.set_pitch(pitch);
    }
}

void ReferenceVoiceRenderer::note_off(std::uint8_t midi_channel,
                                      std::uint8_t key) noexcept {
    if (midi_channel >= m_sustain.size())
        return;
    for (auto& slot : m_slots) {
        if (!slot.runtime.active() || slot.midi_channel != midi_channel ||
            slot.midi_note != key || !slot.key_down)
            continue;
        slot.key_down = false;
        if (m_sustain[midi_channel]) {
            slot.sustain_held = true;
        } else {
            slot.sustain_held = false;
            slot.runtime.trigger_release(release_speed_register(m_release));
        }
    }
}

void ReferenceVoiceRenderer::set_sustain(std::uint8_t midi_channel, bool down) noexcept {
    if (midi_channel >= m_sustain.size())
        return;
    const bool was_down = m_sustain[midi_channel];
    m_sustain[midi_channel] = down;
    if (!was_down || down)
        return;

    for (auto& slot : m_slots) {
        if (slot.runtime.active() && slot.midi_channel == midi_channel &&
            slot.sustain_held && !slot.key_down) {
            slot.sustain_held = false;
            slot.runtime.trigger_release(release_speed_register(m_release));
        }
    }
}

void ReferenceVoiceRenderer::all_notes_off(int midi_channel) noexcept {
    for (auto& slot : m_slots) {
        if (!slot.runtime.active() ||
            (midi_channel >= 0 && slot.midi_channel != static_cast<std::uint8_t>(midi_channel)))
            continue;
        slot.key_down = false;
        const auto channel = slot.midi_channel;
        if (channel < m_sustain.size() && m_sustain[channel]) {
            slot.sustain_held = true;
        } else {
            slot.sustain_held = false;
            slot.runtime.trigger_release(release_speed_register(m_release));
        }
    }
}

void ReferenceVoiceRenderer::all_sound_off(int midi_channel) noexcept {
    for (auto& slot : m_slots) {
        if (!slot.runtime.active() ||
            (midi_channel >= 0 && slot.midi_channel != static_cast<std::uint8_t>(midi_channel)))
            continue;
        slot.runtime.clear();
        slot.key_down = false;
        slot.sustain_held = false;
    }
}

ReferenceRenderFrame ReferenceVoiceRenderer::render_sample() noexcept {
    ReferenceRenderFrame frame{};
    if (!m_bank.ready() && !m_factory_resolver.ready())
        return frame;

    std::int64_t dry_left = 0;
    std::int64_t dry_right = 0;
    std::int64_t reverb = 0;
    std::int64_t chorus_left = 0;
    std::int64_t chorus_right = 0;
    std::int64_t variation_left = 0;
    std::int64_t variation_right = 0;
    const auto& wave = m_factory_resolver.ready()
        ? m_factory_wave_rom : m_bank.wave_rom();

    for (std::size_t i = 0; i < m_slots.size(); ++i) {
        auto& slot = m_slots[i];
        if (!slot.runtime.active())
            continue;

        const auto result = slot.runtime.next(
            wave.data(), wave.size(), m_sample_counter);
        if (!result) {
            frame.fault_channels |= (std::uint32_t{1} << static_cast<unsigned>(i));
            continue;
        }
        if (result.active)
            frame.active_channels |= (std::uint32_t{1} << static_cast<unsigned>(i));
        dry_left += result.buses.dry_left;
        dry_right += result.buses.dry_right;
        reverb += result.buses.reverb;
        chorus_left += result.buses.chorus_left;
        chorus_right += result.buses.chorus_right;
        variation_left += result.buses.variation_left;
        variation_right += result.buses.variation_right;
    }

    Swp00ChannelBus mixed{};
    mixed.dry_left = saturate_i32(dry_left);
    mixed.dry_right = saturate_i32(dry_right);
    mixed.reverb = saturate_i32(reverb);
    mixed.chorus_left = saturate_i32(chorus_left);
    mixed.chorus_right = saturate_i32(chorus_right);
    mixed.variation_left = saturate_i32(variation_left);
    mixed.variation_right = saturate_i32(variation_right);

    const auto output = m_meg.process(mixed);
    frame.dry_left = output.left;
    frame.dry_right = output.right;
    ++m_sample_counter;
    return frame;
}

void ReferenceVoiceRenderer::reset() noexcept {
    for (auto& slot : m_slots)
        slot.runtime.trigger_release();
    m_slots = {};
    m_sustain.fill(false);
    m_pitch_bend_sensitivity.fill(2U);
    m_pitch_wheel.fill(0x2000U);
    m_meg.reset();
    m_active_meg_registers.reset();
    m_factory_meg_program = 0U;
    m_sample_counter = 0;
    m_age_counter = 0;
}

} // namespace qs300
