#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace qs300 {
struct BundleSummary {
    std::filesystem::path root;
    std::uint64_t wave_rom_bytes{};
    std::uint32_t wave_rom_crc32{};
    std::size_t sample_records{};
    std::size_t voice_zone_records{};
    std::size_t unique_voices{};
    std::size_t active_elements{};
    std::size_t resolved_sample_references{};
    std::size_t out_of_range_samples{};
};

struct ValidationResult {
    bool ok{false};
    BundleSummary summary;
    std::string error;
};

ValidationResult inspect_reference_bundle(const std::filesystem::path& directory);
std::string hex32(std::uint32_t value);
}
