#pragma once

#include "qs300/factory_voice_bank.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// Captured bytes from the Element context pointer passed to the H8 AEG builder.
// The context pointer itself is resolved from one of RAM 0x6115A2/0x6115A6/
// 0x6115AA/0x6115AE; these fields are context +0x01, +0x03 and +0x1C.
struct Swp00H8AegReleaseContext {
    bool available{};
    std::uint8_t element_context_index{}; // pointer ordinal: 0..3
    std::uint32_t context_address{};       // resolved H8 pointer
    std::uint8_t selector_guard{};         // context +0x01
    std::uint8_t selector_table_index{};  // context +0x03
    std::uint8_t rate_context{};           // context +0x1C
    std::uint8_t global_selector_enable{}; // H8 RAM 0x6115E6
    std::uint8_t runtime_selector_override{}; // runtime slot +0x4A; init writes 0
};

struct Swp00H8AegReleaseResult {
    std::uint8_t runtime_release_index{1U}; // runtime slot +0x3F
    std::int16_t key_scaling_adjustment{};  // signed runtime slot +0x4B
    std::uint8_t rate_before_key_scaling{};
    std::uint8_t swp00_release_speed{};     // runtime +0x8A, without key-off bit
};

// Reproduces the ROM-backed AEG key-scaling and Release-rate arithmetic.
// Input SubCPU bytes must be the normalized 512 KiB image returned by a
// verified FirmwareRomSet. This class calculates the payload only; H8's
// Key On Delay/update scheduling and actual Note Off event ordering remain
// separate runtime stages.
class Swp00H8AegReleaseResolver final {
public:
    bool load_normalized_sub_cpu(const std::vector<std::uint8_t>& rom,
                                 std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_ready; }

    bool resolve(const FactoryVoiceElement& element,
                 std::uint8_t normalized_midi_key,
                 const Swp00H8AegReleaseContext& context,
                 Swp00H8AegReleaseResult& result,
                 std::string& error) const;

private:
    static constexpr std::size_t kSubCpuBytes = 0x80000U;
    static constexpr std::size_t kReleaseTableAddress = 0x3A302U;
    static constexpr std::size_t kReleaseTableBytes = 0x40U;
    static constexpr std::size_t kSelectorIndexAddress = 0x3A6EAU;
    static constexpr std::size_t kSelectorIndexBytes = 0x80U;

    bool m_ready{};
    std::array<std::uint8_t, kReleaseTableBytes> m_release_table{};
    std::array<std::uint8_t, kSelectorIndexBytes> m_selector_index{};
};

} // namespace qs300
