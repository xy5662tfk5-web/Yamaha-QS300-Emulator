#include "qs300/bundle.hpp"
#include "qs300/crc32.hpp"

#include <charconv>
#include <fstream>
#include <set>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace qs300 {
namespace {
constexpr std::uint64_t kWaveBytes = 4ULL * 1024ULL * 1024ULL;
constexpr std::uint32_t kWaveCrc = 0x4261C0BCU;

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}
std::vector<std::string> split_pipe(const std::string& line) {
    std::vector<std::string> out;
    std::size_t start = 0;
    for (;;) {
        const auto end = line.find('|', start);
        if (end == std::string::npos) { out.push_back(line.substr(start)); break; }
        out.push_back(line.substr(start, end - start));
        start = end + 1;
    }
    return out;
}
bool parse_u64(std::string text, std::uint64_t& value) {
    text = trim(std::move(text));
    if (text.empty()) return false;
    int base = 10;
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text.erase(0, 2); base = 16;
    }
    const auto* begin = text.data();
    const auto* end = begin + text.size();
    const auto result = std::from_chars(begin, end, value, base);
    return result.ec == std::errc{} && result.ptr == end;
}
bool parse_i64(std::string text, std::int64_t& value) {
    text = trim(std::move(text));
    if (text.empty()) return false;
    if (text.front() == '+') text.erase(0, 1);
    if (text.empty()) return false;
    const auto* begin = text.data();
    const auto* end = begin + text.size();
    const auto result = std::from_chars(begin, end, value, 10);
    return result.ec == std::errc{} && result.ptr == end;
}
std::string ini_value(const std::filesystem::path& path, const std::string& key) {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const auto pos = line.find('=');
        if (pos != std::string::npos && trim(line.substr(0, pos)) == key)
            return trim(line.substr(pos + 1));
    }
    return {};
}
bool read_binary(const std::filesystem::path& path, std::vector<std::uint8_t>& data,
                 std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "cannot open " + path.string(); return false; }
    in.seekg(0, std::ios::end);
    const auto end = in.tellg();
    if (end < 0) { error = "cannot determine size of " + path.string(); return false; }
    data.resize(static_cast<std::size_t>(end));
    in.seekg(0, std::ios::beg);
    if (!data.empty()) in.read(reinterpret_cast<char*>(data.data()),
                               static_cast<std::streamsize>(data.size()));
    if (!in && !data.empty()) { error = "failed reading " + path.string(); return false; }
    return true;
}
bool parse_samples(const std::filesystem::path& path,
                   std::unordered_map<std::string, std::pair<std::uint64_t,std::uint64_t>>& samples,
                   std::string& error) {
    std::ifstream in(path);
    if (!in) { error = "cannot open " + path.string(); return false; }
    std::string line; std::size_t line_no = 0;
    while (std::getline(in, line)) {
        ++line_no;
        if (trim(line).empty() || trim(line)[0] == '#') continue;
        const auto f = split_pipe(line);
        if (f.size() != 11) { error = "samples.psv line " + std::to_string(line_no) + ": expected 11 fields"; return false; }
        std::uint64_t address = 0, length = 0;
        if (!parse_u64(f[2], address) || !parse_u64(f[3], length) ||
            f[0].empty() || !samples.emplace(f[0], std::make_pair(address,length)).second) {
            error = "invalid or duplicate sample record at line " + std::to_string(line_no); return false;
        }
    }
    return true;
}
bool parse_voices(const std::filesystem::path& path,
                  const std::unordered_map<std::string, std::pair<std::uint64_t,std::uint64_t>>& samples,
                  std::uint64_t wave_bytes, BundleSummary& summary, std::string& error) {
    std::ifstream in(path);
    if (!in) { error = "cannot open " + path.string(); return false; }
    std::set<std::string> voices, elements;
    std::set<std::string> used_samples;
    std::string line; std::size_t line_no = 0;
    while (std::getline(in, line)) {
        ++line_no;
        if (trim(line).empty() || trim(line)[0] == '#') continue;
        const auto f = split_pipe(line);
        if (f.size() != 33) { error = "voices.psv line " + std::to_string(line_no) + ": expected 33 fields"; return false; }
        std::uint64_t bank_msb=0, bank_lsb=0, program=0, element=0;
        if (!parse_u64(f[1],bank_msb) || !parse_u64(f[2],bank_lsb) ||
            !parse_u64(f[3],program) || !parse_u64(f[32],element) ||
            bank_msb>127 || bank_lsb>127 || program<1 || program>128 || element>3) {
            error = "invalid voice selector/element at voices.psv line " + std::to_string(line_no); return false;
        }
        std::uint64_t kl=0,kh=0,vl=0,vh=0,rk=0,rp=0;
        std::int64_t ft=0;
        if (!parse_u64(f[4],kl) || !parse_u64(f[5],kh) || !parse_u64(f[6],vl) ||
            !parse_u64(f[7],vh) || !parse_u64(f[8],rk) || !parse_i64(f[9],ft) ||
            !parse_u64(f[10],rp) || kl>kh || kh>127 || vl>vh || vh>127 ||
            rk>127 || ft < -32768 || ft > 32767 || rp > 0xFFFFU) {
            error = "invalid key/velocity/root zone at voices.psv line " + std::to_string(line_no); return false;
        }
        const auto sample_it = samples.find(f[11]);
        if (sample_it == samples.end()) { error = "unknown sample id " + f[11]; return false; }
        if (sample_it->second.first > wave_bytes ||
            sample_it->second.second > wave_bytes - sample_it->second.first) {
            error = "sample span outside Wave ROM for " + f[11]; return false;
        }
        for (std::size_t i=16; i<32; ++i) {
            std::uint64_t reg=0;
            if (!parse_u64(f[i],reg) || reg>255) {
                error = "invalid SWP00 register byte at voices.psv line " + std::to_string(line_no); return false;
            }
        }
        const auto voice = std::to_string(bank_msb)+":"+std::to_string(bank_lsb)+":"+std::to_string(program);
        voices.insert(voice);
        elements.insert(voice+":"+std::to_string(element));
        used_samples.insert(f[11]);
        ++summary.voice_zone_records;
    }
    summary.unique_voices = voices.size();
    summary.active_elements = elements.size();
    summary.resolved_sample_references = used_samples.size();
    return true;
}
} // namespace

ValidationResult inspect_reference_bundle(const std::filesystem::path& directory) {
    ValidationResult result;
    result.summary.root = directory;
    if (!std::filesystem::is_directory(directory)) {
        result.error = "bundle path is not a directory: " + directory.string();
        return result;
    }
    const auto ini = directory / "runtime.ini";
    if (!std::filesystem::is_regular_file(ini)) { result.error = "missing runtime.ini"; return result; }
    const auto wave_name = ini_value(ini, "wave_rom_1");
    const auto crc_text = ini_value(ini, "wave_rom_1_crc32");
    if (wave_name != "wave1.bin") { result.error = "runtime.ini must name wave1.bin as wave_rom_1"; return result; }
    std::uint64_t declared_crc = 0;
    if (!parse_u64(crc_text, declared_crc) || declared_crc > 0xFFFFFFFFULL) {
        result.error = "runtime.ini has an invalid wave_rom_1_crc32"; return result;
    }
    std::vector<std::uint8_t> wave;
    if (!read_binary(directory / wave_name, wave, result.error)) return result;
    result.summary.wave_rom_bytes = wave.size();
    result.summary.wave_rom_crc32 = crc32(wave);
    if (wave.size() != kWaveBytes) {
        result.error = "Wave ROM size mismatch: expected 4194304 bytes, got " + std::to_string(wave.size()); return result;
    }
    if (result.summary.wave_rom_crc32 != kWaveCrc ||
        result.summary.wave_rom_crc32 != static_cast<std::uint32_t>(declared_crc)) {
        result.error = "Wave ROM CRC32 mismatch: expected QS300 0x4261C0BC and runtime.ini " +
                       hex32(static_cast<std::uint32_t>(declared_crc)) + ", got " +
                       hex32(result.summary.wave_rom_crc32); return result;
    }
    std::unordered_map<std::string,std::pair<std::uint64_t,std::uint64_t>> samples;
    if (!parse_samples(directory / "samples.psv", samples, result.error)) return result;
    result.summary.sample_records = samples.size();
    if (!parse_voices(directory / "voices.psv", samples, wave.size(), result.summary, result.error)) return result;
    result.ok = true;
    return result;
}

std::string hex32(std::uint32_t value) {
    constexpr char digits[] = "0123456789ABCDEF";
    std::string out(10, '0'); out[0]='0'; out[1]='x';
    for (unsigned i=0; i<8U; ++i) {
        const auto shift = (7U - i) * 4U;
        out[static_cast<std::size_t>(2U + i)] = digits[(value >> shift) & 0xFU];
    }
    return out;
}
} // namespace qs300
