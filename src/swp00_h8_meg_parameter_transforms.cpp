#include "qs300/swp00_h8_meg_parameter_transforms.hpp"

#include <cstddef>
#include <cstdint>

namespace qs300 {
namespace {
bool range_ok(std::size_t size, std::size_t offset, std::size_t count) noexcept {
    return offset <= size && count <= size - offset;
}

std::int32_t signed_word(std::uint16_t value) noexcept {
    return value <= 0x7FFFU ? static_cast<std::int32_t>(value)
                            : static_cast<std::int32_t>(value) - 0x10000;
}

std::uint16_t read_be16(const std::vector<std::uint8_t>& rom,
                        std::size_t address) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(rom[address]) << 8U) |
        static_cast<std::uint16_t>(rom[address + 1U]));
}

template <std::size_t N>
bool monotonic_non_decreasing(const std::array<std::uint16_t, N>& values) noexcept {
    for (std::size_t i = 1; i < N; ++i)
        if (values[i] < values[i - 1U])
            return false;
    return true;
}

std::int32_t arithmetic_shift_right(std::int32_t value, unsigned shift) noexcept {
    if (shift == 0U) return value;
    const auto divisor = static_cast<std::int32_t>(1U << shift);
    if (value >= 0) return value / divisor;
    return -(((-value) + divisor - 1) / divisor);
}
} // namespace

bool Swp00H8MegParameterTransforms::load(const FirmwareRomSet& firmware, std::string& error) {
    if (!firmware.ready()) {
        clear();
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), error);
}

bool Swp00H8MegParameterTransforms::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom, std::string& error) {
    clear();
    error.clear();
    if (rom.size() != kRomBytes) {
        error = "Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    if (!range_ok(rom.size(), kFamilyATableAddress, kFamilyACoefficients) ||
        !range_ok(rom.size(), kFamilyBTableAddress, kFamilyBCoefficients) ||
        !range_ok(rom.size(), kFamilyCTableAddress, kFamilyCCoefficients) ||
        !range_ok(rom.size(), kScalarParameterTableAddress,
                  kScalarParameterEntries * 2U) ||
        !range_ok(rom.size(), kPhaseDifferenceTableAddress,
                  kPhaseDifferenceEntries * 2U) ||
        !range_ok(rom.size(), kWetDryTableAddress, kWetDryEntries * 2U) ||
        !range_ok(rom.size(), kCoefficientGroupAddresses[0], kCoefficientGroupWidth) ||
        !range_ok(rom.size(), kCoefficientGroupAddresses[1], kCoefficientGroupWidth) ||
        !range_ok(rom.size(), kCoefficientGroupAddresses[2], kCoefficientGroupWidth) ||
        !range_ok(rom.size(), kCoefficientGroupAddresses[3], kCoefficientGroupWidth)) {
        error = "QS300 H8 MEG coefficient/lookup tables are outside SubCPU ROM";
        return false;
    }
    for (std::size_t i = 0; i < m_family_a.size(); ++i)
        m_family_a[i] = rom[kFamilyATableAddress + i];
    for (std::size_t i = 0; i < m_family_b.size(); ++i)
        m_family_b[i] = rom[kFamilyBTableAddress + i];
    for (std::size_t i = 0; i < m_family_c.size(); ++i)
        m_family_c[i] = rom[kFamilyCTableAddress + i];
    for (std::size_t i = 0; i < m_scalar_parameter.size(); ++i)
        m_scalar_parameter[i] = read_be16(rom, kScalarParameterTableAddress + i * 2U);
    for (std::size_t i = 0; i < m_phase_difference.size(); ++i)
        m_phase_difference[i] = read_be16(rom, kPhaseDifferenceTableAddress + i * 2U);
    for (std::size_t i = 0; i < m_wet_dry.size(); ++i)
        m_wet_dry[i] = read_be16(rom, kWetDryTableAddress + i * 2U);
    for (std::size_t group = 0; group < m_coefficient_groups.size(); ++group) {
        for (std::size_t i = 0; i < m_coefficient_groups[group].size(); ++i) {
            const auto index = rom[kCoefficientGroupAddresses[group] + i];
            if (index >= 0xC0U) {
                clear();
                error = "QS300 H8 MEG coefficient group contains an invalid constant index";
                return false;
            }
            m_coefficient_groups[group][i] = index;
        }
    }

    // Endpoints and monotonicity are part of the audited QS300 ROM table shape.
    // The contents remain ROM-derived; this validates rather than synthesizes them.
    if (!monotonic_non_decreasing(m_scalar_parameter) ||
        !monotonic_non_decreasing(m_phase_difference) ||
        !monotonic_non_decreasing(m_wet_dry) ||
        m_scalar_parameter.front() != 0U || m_scalar_parameter.back() != 886U ||
        m_phase_difference.front() != 0U || m_phase_difference.back() != 500U ||
        m_wet_dry.front() != 0U || m_wet_dry.back() != 512U) {
        clear();
        error = "QS300 H8 MEG scalar/phase/wet-dry ROM lookup tables failed audit validation";
        return false;
    }
    m_ready = true;
    return true;
}

void Swp00H8MegParameterTransforms::clear() noexcept {
    m_ready = false;
    m_family_a.fill(0U);
    m_family_b.fill(0U);
    m_family_c.fill(0U);
    m_scalar_parameter.fill(0U);
    m_phase_difference.fill(0U);
    m_wet_dry.fill(0U);
    for (auto& group : m_coefficient_groups)
        group.fill(0U);
}

std::uint16_t Swp00H8MegParameterTransforms::unsigned_128_over_127(
    std::uint8_t value) noexcept {
    const auto product = static_cast<std::uint16_t>(static_cast<std::uint16_t>(value) * 0x80U);
    return static_cast<std::uint16_t>(product / 0x7FU);
}

std::uint16_t Swp00H8MegParameterTransforms::bipolar_512_over_127(
    std::uint8_t value) noexcept {
    if (value == 0x7FU) return 0x0201U;
    if (value == 0x81U) return 0x01FFU;
    const auto signed_value = value <= 0x7FU
        ? static_cast<std::int32_t>(value)
        : static_cast<std::int32_t>(value) - 0x100;
    const auto quotient = (signed_value * 0x200) / 0x7F;
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(-quotient) & 0x03FFU);
}

namespace {
std::uint16_t centered_scale(std::uint16_t value, std::uint16_t coefficient) noexcept {
    const auto centered = static_cast<std::uint16_t>(value - 0x40U);
    const auto product = static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(centered) * static_cast<std::uint32_t>(coefficient));
    const auto shifted = arithmetic_shift_right(signed_word(product), 4U);
    return static_cast<std::uint16_t>(static_cast<std::uint32_t>(shifted) & 0x03FFU);
}
} // namespace

std::uint16_t Swp00H8MegParameterTransforms::centered_125_over_16(
    std::uint16_t value) noexcept {
    return centered_scale(value, 0x7DU);
}

std::uint16_t Swp00H8MegParameterTransforms::centered_94_over_16(
    std::uint16_t value) noexcept {
    return centered_scale(value, 0x5EU);
}

std::uint32_t Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(
    std::uint16_t value) noexcept {
    return (static_cast<std::uint32_t>(value) * 0x468FU) >> 12U;
}

std::int32_t Swp00H8MegParameterTransforms::multiply_0x70e5_high_word(
    std::uint16_t value) noexcept {
    const auto product = static_cast<std::uint32_t>(value) * 0x70E5U;
    const auto high_word = static_cast<std::uint16_t>(product >> 16U);
    return signed_word(high_word);
}

std::int16_t Swp00H8MegParameterTransforms::multiply_word_and_shift_six(
    std::uint8_t coefficient, std::uint16_t value) noexcept {
    const auto product = static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(coefficient) * static_cast<std::uint32_t>(value));
    return static_cast<std::int16_t>(arithmetic_shift_right(signed_word(product), 6U));
}


bool Swp00H8MegParameterTransforms::lookup_scalar_parameter(
    std::uint8_t index, std::uint16_t& result, std::string& error) const noexcept {
    result = 0U;
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (static_cast<std::size_t>(index) >= m_scalar_parameter.size()) {
        error = "QS300 H8 MEG scalar parameter LUT index exceeds 127";
        return false;
    }
    result = m_scalar_parameter[index];
    return true;
}

bool Swp00H8MegParameterTransforms::lookup_phase_difference(
    std::uint8_t index, std::uint16_t& result, std::string& error) const noexcept {
    result = 0U;
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (static_cast<std::size_t>(index) >= m_phase_difference.size()) {
        error = "QS300 H8 MEG phase-difference LUT index exceeds 127";
        return false;
    }
    result = m_phase_difference[index];
    return true;
}

bool Swp00H8MegParameterTransforms::lookup_wet_dry(
    std::uint8_t index, std::uint16_t& result, std::string& error) const noexcept {
    result = 0U;
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (static_cast<std::size_t>(index) >= m_wet_dry.size()) {
        error = "QS300 H8 MEG wet/dry LUT index exceeds 128";
        return false;
    }
    result = m_wet_dry[index];
    return true;
}


bool Swp00H8MegParameterTransforms::resolve_effect_handler_groups(
    std::uint8_t selector,
    std::array<std::uint8_t, kCoefficientGroupCount>& groups,
    std::uint8_t& group_count,
    std::string& error) const noexcept {
    groups = {};
    group_count = 0U;
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (selector == 0x45U) {
        groups = {{1U,2U,3U,4U}};
        group_count = 4U;
        return true;
    }
    if (selector == 0x46U) {
        groups = {{1U,2U,0U,0U}};
        group_count = 2U;
        return true;
    }
    error = "QS300 H8 MEG effect handler selector is not mapped";
    return false;
}

bool Swp00H8MegParameterTransforms::coefficient_group_register_indices(
    std::uint8_t group,
    std::array<std::uint8_t, kCoefficientGroupWidth>& indices,
    std::string& error) const noexcept {
    indices = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (group == 0U || group > kCoefficientGroupCount) {
        error = "QS300 H8 MEG coefficient group must be 1..4";
        return false;
    }
    indices = m_coefficient_groups[static_cast<std::size_t>(group - 1U)];
    return true;
}

bool Swp00H8MegParameterTransforms::scale_family_a(
    std::uint8_t selector, std::uint16_t value, std::int16_t& result,
    std::string& error) const noexcept {
    result = 0; error.clear();
    if (!m_ready) { error = "QS300 H8 MEG transform tables are not loaded"; return false; }
    if (selector >= kFamilyACoefficients) { error = "QS300 H8 Family-A selector exceeds 12"; return false; }
    result = multiply_word_and_shift_six(m_family_a[selector], value);
    return true;
}

bool Swp00H8MegParameterTransforms::scale_family_b(
    std::uint8_t selector, std::uint16_t value, std::int16_t& result,
    std::string& error) const noexcept {
    result = 0; error.clear();
    if (!m_ready) { error = "QS300 H8 MEG transform tables are not loaded"; return false; }
    if (selector >= kFamilyBCoefficients) { error = "QS300 H8 Family-B selector exceeds 14"; return false; }
    result = multiply_word_and_shift_six(m_family_b[selector], value);
    return true;
}

bool Swp00H8MegParameterTransforms::scale_family_c(
    std::uint8_t mode, std::uint8_t selector, std::uint16_t value,
    std::int16_t& result, std::string& error) const noexcept {
    result = 0; error.clear();
    if (!m_ready) { error = "QS300 H8 MEG transform tables are not loaded"; return false; }
    if (mode > 2U || selector >= 23U) { error = "QS300 H8 Family-C selector expects mode 0..2 and index 0..22"; return false; }
    const auto index = static_cast<std::size_t>(mode) * 23U + static_cast<std::size_t>(selector);
    result = multiply_word_and_shift_six(m_family_c[index], value);
    return true;
}

} // namespace qs300
