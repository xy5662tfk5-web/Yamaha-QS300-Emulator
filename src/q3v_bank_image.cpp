#include "qs300/q3v_bank_image.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <utility>

namespace qs300 {
namespace {
constexpr std::array<std::uint8_t, 16> kQ3VMagic{{
    'Y', 'Q', '3', 'V', 'I', 'C', ' ', ' ', ' ', ' ', ' ', 'V', '1', '.', '0', '0'
}};

std::string decode_name(const std::uint8_t* bytes, std::size_t length) {
    while (length > 0U &&
           (bytes[length - 1U] == 0U || bytes[length - 1U] == 0x20U)) {
        --length;
    }
    return std::string(reinterpret_cast<const char*>(bytes), length);
}

std::uint16_t decode_14bit(const std::uint8_t high,
                           const std::uint8_t low) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(high & 0x7FU) << 7U) |
        static_cast<std::uint16_t>(low & 0x7FU));
}

bool fail(std::string& error, const std::string& message) {
    error = message;
    return false;
}
} // namespace

bool Q3VBankImage::load(const std::vector<std::uint8_t>& bytes,
                        std::string& error) {
    clear();
    error.clear();

    if (bytes.size() != kFileBytes) {
        std::ostringstream message;
        message << "Full-bank Q3V image must be exactly 0x" << std::hex
                << kFileBytes << " bytes; received 0x" << bytes.size();
        return fail(error, message.str());
    }

    if (!std::equal(kQ3VMagic.begin(), kQ3VMagic.end(), bytes.begin())) {
        return fail(error, "Unrecognized Q3V header; expected YQ3VIC V1.00");
    }

    // Empirically established section boundaries for the 32-KiB full-bank
    // image. The 16-byte per-slot extension and 3-byte trailer remain opaque:
    // their pointer/metadata semantics have not yet been proven.
    constexpr std::size_t kExtensionsEnd =
        kSlotExtensionOffset + kVoiceCount * kSlotExtensionBytes;
    constexpr std::size_t kCommonEnd =
        kCommonOffset + kVoiceCount * kCommonBytes;
    constexpr std::size_t kPoolEnd =
        kElementPoolOffset + kElementPoolCapacity * kElementBytes;
    constexpr std::size_t kTrailerEnd =
        kTrailerOffset + kVoiceCount * kTrailerBytes;

    static_assert(kExtensionsEnd == kCommonOffset, "Q3V extension layout mismatch");
    static_assert(kCommonEnd == kElementPoolOffset, "Q3V Common layout mismatch");
    static_assert(kPoolEnd == kTrailerOffset, "Q3V Element pool layout mismatch");
    static_assert(kTrailerEnd == kFileBytes, "Q3V trailer layout mismatch");

    std::vector<Q3VVoiceRecord> voices;
    voices.reserve(kVoiceCount);
    Q3VBankSummary summary{};
    summary.voice_count = kVoiceCount;
    summary.element_pool_capacity = kElementPoolCapacity;
    summary.file_size = bytes.size();

    for (std::size_t slot = 0; slot < kVoiceCount; ++slot) {
        Q3VVoiceRecord voice;
        voice.slot = static_cast<std::uint8_t>(slot);
        voice.common_offset = kCommonOffset + slot * kCommonBytes;

        const std::size_t extension_offset =
            kSlotExtensionOffset + slot * kSlotExtensionBytes;
        std::copy_n(bytes.data() + extension_offset,
                    kSlotExtensionBytes, voice.slot_extension_raw.begin());

        const auto* common = bytes.data() + voice.common_offset;
        std::copy_n(common, kCommonBytes, voice.common_raw.begin());
        voice.name = decode_name(common, 10U);
        voice.category = common[0x0AU];
        voice.element_switch_mask = common[0x0BU];

        if ((voice.element_switch_mask & 0xF0U) != 0U) {
            return fail(error, "Invalid Element Switch mask in Q3V slot " +
                               std::to_string(slot));
        }

        const auto mask = voice.element_switch_mask;
        voice.element_count = static_cast<std::uint8_t>(
            ((mask >> 0U) & 1U) +
            ((mask >> 1U) & 1U) +
            ((mask >> 2U) & 1U) +
            ((mask >> 3U) & 1U));
        voice.voice_level = common[0x0CU];

        summary.active_elements_from_voice_masks += voice.element_count;
        switch (voice.element_count) {
            case 1U: ++summary.voices_with_one_element; break;
            case 2U: ++summary.voices_with_two_elements; break;
            case 3U: ++summary.voices_with_three_elements; break;
            case 4U: ++summary.voices_with_four_elements; break;
            default: break;
        }

        const std::size_t trailer_offset =
            kTrailerOffset + slot * kTrailerBytes;
        std::copy_n(bytes.data() + trailer_offset,
                    kTrailerBytes, voice.trailer_raw.begin());

        voices.push_back(std::move(voice));
    }

    if (summary.active_elements_from_voice_masks > kElementPoolCapacity) {
        return fail(error, "Q3V Voice masks exceed the 280-Element pool capacity");
    }

    std::vector<Q3VElementPoolRecord> pool;
    pool.reserve(kElementPoolCapacity);
    for (std::size_t index = 0; index < kElementPoolCapacity; ++index) {
        Q3VElementPoolRecord element;
        element.pool_slot = static_cast<std::uint16_t>(index);
        const std::size_t offset = kElementPoolOffset + index * kElementBytes;
        const auto* raw = bytes.data() + offset;
        std::copy_n(raw, kElementBytes, element.raw.begin());
        element.wave_number = decode_14bit(raw[0x00U], raw[0x01U]);
        element.note_low = raw[0x02U];
        element.note_high = raw[0x03U];
        element.velocity_low = raw[0x04U];
        element.velocity_high = raw[0x05U];
        pool.push_back(std::move(element));
    }

    m_header_raw = {};
    std::copy_n(bytes.data(), kHeaderBytes, m_header_raw.begin());
    m_voices = std::move(voices);
    m_element_pool = std::move(pool);
    m_summary = summary;
    m_ready = true;
    return true;
}

void Q3VBankImage::clear() noexcept {
    m_ready = false;
    m_summary = {};
    m_header_raw = {};
    m_voices.clear();
    m_element_pool.clear();
}

const Q3VVoiceRecord* Q3VBankImage::voice(
    std::uint8_t zero_based_slot) const noexcept {
    if (!m_ready || static_cast<std::size_t>(zero_based_slot) >= m_voices.size()) {
        return nullptr;
    }
    return &m_voices[static_cast<std::size_t>(zero_based_slot)];
}

} // namespace qs300
