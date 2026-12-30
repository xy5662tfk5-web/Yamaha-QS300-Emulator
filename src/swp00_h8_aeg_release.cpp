#include "qs300/swp00_h8_aeg_release.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace qs300 {
namespace {

int arithmetic_shift_right_one(int value) noexcept {
    // H8 SHAR.W rounds negative odd values toward negative infinity.
    return value >= 0 ? value / 2 : -(((-value) + 1) / 2);
}

std::int16_t sign_extend_byte(std::uint8_t value) noexcept {
    return static_cast<std::int16_t>(
        value < 0x80U ? static_cast<int>(value)
                      : static_cast<int>(value) - 0x100);
}

} // namespace

bool Swp00H8AegReleaseResolver::load_normalized_sub_cpu(
    const std::vector<std::uint8_t>& rom, std::string& error) {
    clear();
    error.clear();
    if (rom.size() != kSubCpuBytes) {
        error = "Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    if (kReleaseTableAddress + kReleaseTableBytes > rom.size() ||
        kSelectorIndexAddress + kSelectorIndexBytes > rom.size()) {
        error = "QS300 AEG Release lookup tables are outside the normalized SubCPU ROM";
        return false;
    }

    std::copy_n(rom.data() + kReleaseTableAddress,
                m_release_table.size(),m_release_table.begin());
    std::copy_n(rom.data() + kSelectorIndexAddress,
                m_selector_index.size(),m_selector_index.begin());
    m_ready = true;
    return true;
}

void Swp00H8AegReleaseResolver::clear() noexcept {
    m_ready = false;
    m_release_table.fill(0U);
    m_selector_index.fill(0U);
}

bool Swp00H8AegReleaseResolver::resolve(
    const FactoryVoiceElement& element,
    std::uint8_t normalized_midi_key,
    const Swp00H8AegReleaseContext& context,
    Swp00H8AegReleaseResult& result,
    std::string& error) const {
    result = {};
    error.clear();

    if (!m_ready) {
        error = "QS300 H8 AEG Release tables are not loaded";
        return false;
    }
    if (!context.available) {
        error = "QS300 H8 Element AEG Release context was not captured";
        return false;
    }
    if (normalized_midi_key > 127U ||
        element.aeg_rate_scaling < -64 ||
        element.aeg_rate_scaling > 63 ||
        element.aeg_rate_scaling_center > 127U) {
        error = "QS300 AEG key-scaling inputs are outside their verified ranges";
        return false;
    }

    // H8 0x0BC08:
    //   R1 = normalized_key - Element[0x45] (16-bit unsigned arithmetic)
    //   R0 = (Element[0x44] - 0x40) << 4 (16-bit wrapping)
    //   MULXU.W R1,ER0; store R0H, i.e. bits 8..15 of the low word.
    const auto encoded_rate = static_cast<std::uint16_t>(
        element.aeg_rate_scaling + 0x40);
    const auto centered_rate = static_cast<std::uint16_t>(
        encoded_rate - static_cast<std::uint16_t>(0x40U));
    const auto rate_operand = static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(centered_rate) * 16U);
    const auto key_distance = static_cast<std::uint16_t>(
        static_cast<int>(normalized_midi_key) -
        static_cast<int>(element.aeg_rate_scaling_center));
    const auto product = static_cast<std::uint32_t>(rate_operand) *
                         static_cast<std::uint32_t>(key_distance);
    const auto product_low_word = static_cast<std::uint16_t>(product & 0xFFFFU);
    const auto key_scale_byte = static_cast<std::uint8_t>(
        (product_low_word >> 8U) & 0xFFU);
    const auto key_scale_adjustment = sign_extend_byte(key_scale_byte);

    // H8 0x129D4 initializes runtime +0x3F. The runtime slot initializer
    // writes +0x4A = 0 before this selector is called.
    std::uint8_t release_index = 1U;
    if (context.runtime_selector_override == 0U &&
        context.global_selector_enable != 0U &&
        context.selector_guard < 0x40U) {
        if (context.selector_table_index >= m_selector_index.size()) {
            error = "QS300 AEG selector indexes beyond the verified 0x3A6EA table";
            return false;
        }
        release_index = m_selector_index[context.selector_table_index];
    }

    // H8 0x11F70 uses an unsigned context byte minus 0x40, then branches on
    // the signed 16-bit result. No MIDI-channel or factory-voice guess enters.
    const auto context_delta =
        static_cast<int>(context.rate_context) - 0x40;
    auto base_rate = static_cast<int>(element.aeg_release_rate);

    if (context_delta <= 0) {
        // H8 branches around the rate adjustment entirely when the incoming
        // release rate is already greater than 0x37; it does not clamp it here.
        if (base_rate <= 0x37) {
            base_rate -= arithmetic_shift_right_one(context_delta);
            if (base_rate > 0x37)
                base_rate = 0x37;
        }
    } else {
        const auto table_index = static_cast<int>(release_index) + context_delta;
        if (table_index < 0 ||
            table_index >= static_cast<int>(m_release_table.size())) {
            error = "QS300 AEG Release context indexes beyond the verified 0x3A302 lookup table";
            return false;
        }
        const auto table_rate = static_cast<int>(
            m_release_table[static_cast<std::size_t>(table_index)]);
        base_rate = std::min(base_rate,table_rate);
    }

    auto final_rate = base_rate + static_cast<int>(key_scale_adjustment);
    final_rate = std::clamp(final_rate,1,0x3F);

    result.runtime_release_index = release_index;
    result.key_scaling_adjustment = key_scale_adjustment;
    result.rate_before_key_scaling = static_cast<std::uint8_t>(
        std::clamp(base_rate,0,0xFF));
    // H8 0x11FD2 shifts the final clamped 1..0x3F rate left by one.
    // The updater adds bit 7 later when it writes the AWM2 key-off register.
    result.swp00_release_speed = static_cast<std::uint8_t>(final_rate * 2);
    return true;
}

} // namespace qs300
