#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

struct Q3VVoiceRecord {
    std::uint8_t slot{}; // zero-based user-voice slot
    std::string name;
    std::uint8_t category{};
    std::uint8_t element_switch_mask{};
    std::uint8_t element_count{};
    std::uint8_t voice_level{};
    std::size_t common_offset{};
    std::array<std::uint8_t, 0x10> slot_extension_raw{};
    std::array<std::uint8_t, 0x3D> common_raw{};
    std::array<std::uint8_t, 0x03> trailer_raw{};
};

struct Q3VElementPoolRecord {
    std::uint16_t pool_slot{};
    std::uint16_t wave_number{};
    std::uint8_t note_low{};
    std::uint8_t note_high{};
    std::uint8_t velocity_low{};
    std::uint8_t velocity_high{};
    std::array<std::uint8_t, 0x50> raw{};
};

struct Q3VBankSummary {
    std::size_t voice_count{};
    std::size_t element_pool_capacity{};
    std::size_t active_elements_from_voice_masks{};
    std::size_t voices_with_one_element{};
    std::size_t voices_with_two_elements{};
    std::size_t voices_with_three_elements{};
    std::size_t voices_with_four_elements{};
    std::size_t file_size{};
};

class Q3VBankImage final {
public:
    static constexpr std::size_t kFileBytes = 0x8000;
    static constexpr std::size_t kHeaderBytes = 0x80;
    static constexpr std::size_t kVoiceCount = 128;
    static constexpr std::size_t kSlotExtensionOffset = 0x80;
    static constexpr std::size_t kSlotExtensionBytes = 0x10;
    static constexpr std::size_t kCommonOffset = 0x880;
    static constexpr std::size_t kCommonBytes = 0x3D;
    static constexpr std::size_t kElementPoolOffset = 0x2700;
    static constexpr std::size_t kElementBytes = 0x50;
    static constexpr std::size_t kElementPoolCapacity = 280;
    static constexpr std::size_t kTrailerOffset = 0x7E80;
    static constexpr std::size_t kTrailerBytes = 0x03;

    bool load(const std::vector<std::uint8_t>& bytes, std::string& error);
    void clear() noexcept;

    bool ready() const noexcept { return m_ready; }
    const Q3VBankSummary& summary() const noexcept { return m_summary; }
    const std::array<std::uint8_t, kHeaderBytes>& header_raw() const noexcept {
        return m_header_raw;
    }
    const std::vector<Q3VVoiceRecord>& voices() const noexcept { return m_voices; }
    const std::vector<Q3VElementPoolRecord>& element_pool() const noexcept {
        return m_element_pool;
    }
    const Q3VVoiceRecord* voice(std::uint8_t zero_based_slot) const noexcept;

private:
    bool m_ready{};
    Q3VBankSummary m_summary{};
    std::array<std::uint8_t, kHeaderBytes> m_header_raw{};
    std::vector<Q3VVoiceRecord> m_voices;
    std::vector<Q3VElementPoolRecord> m_element_pool;
};

} // namespace qs300
