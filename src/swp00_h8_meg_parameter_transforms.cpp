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
        !range_ok(rom.size(), kScalarParameterRegisterIndexAddress,1U) ||
        !range_ok(rom.size(), kPhaseDifferenceTableAddress,
                  kPhaseDifferenceEntries * 2U) ||
        !range_ok(rom.size(), kWetDryTableAddress, kWetDryEntries * 2U) ||
        !range_ok(rom.size(), kCommonParameterRangeSelectorTableAddress,
                  kCommonParameterRangeModeCount * kCommonParameterRangeSelectorCount) ||
        !range_ok(rom.size(), kCommonParameterRangeRecordTableAddress,
                  22U * kCommonParameterRangeRecordBytes) ||
        !range_ok(rom.size(), kCoefficientGroupAddresses[0], kCoefficientGroupWidth) ||
        !range_ok(rom.size(), kCoefficientGroupAddresses[1], kCoefficientGroupWidth) ||
        !range_ok(rom.size(), kCoefficientGroupAddresses[2], kCoefficientGroupWidth) ||
        !range_ok(rom.size(), kCoefficientGroupAddresses[3], kCoefficientGroupWidth) ||
        !range_ok(rom.size(), kParameter2RegisterIndexAddresses[0], 1U) ||
        !range_ok(rom.size(), kParameter2RegisterIndexAddresses[1], 1U) ||
        !range_ok(rom.size(), kParameter2RegisterIndexAddresses[2], 1U) ||
        !range_ok(rom.size(), kParameter2RegisterIndexAddresses[3], 1U) ||
        !range_ok(rom.size(), kParameter3RegisterIndexAddresses[0], 1U) ||
        !range_ok(rom.size(), kParameter3RegisterIndexAddresses[1], 1U) ||
        !range_ok(rom.size(), kParameter4OffsetIndexAddress,kParameter4OffsetIndexCount) ||
        !range_ok(rom.size(), kParameter4AuxConstantIndexAddress,1U) ||
        !range_ok(rom.size(), kParameter10RegisterIndexAddress,kParameter10RegisterIndexCount) ||
        !range_ok(rom.size(), kEqLowSourceTableAddress,kEqRegisterCount) ||
        !range_ok(rom.size(), kEqLowDestinationTableAddress,kEqRegisterCount) ||
        !range_ok(rom.size(), kEqHighSourceTableAddress,kEqRegisterCount) ||
        !range_ok(rom.size(), kEqHighDestinationTableAddress,kEqRegisterCount)) {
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
    m_scalar_parameter_register_index = rom[kScalarParameterRegisterIndexAddress];
    if (m_scalar_parameter_register_index >= 0xC0U) {
        clear();
        error = "QS300 H8 scalar-parameter destination index is outside the constant bank";
        return false;
    }
    for (std::size_t i = 0; i < m_phase_difference.size(); ++i)
        m_phase_difference[i] = read_be16(rom, kPhaseDifferenceTableAddress + i * 2U);
    for (std::size_t i = 0; i < m_wet_dry.size(); ++i)
        m_wet_dry[i] = read_be16(rom, kWetDryTableAddress + i * 2U);

    // H8 0x28EF8 resolves the Family-C mode/selector to a 0x40-byte
    // min/max record, and 0x28F7C clamps the staged signed words by ID.
    for (std::size_t mode = 0; mode < m_common_parameter_ranges.size(); ++mode) {
        for (std::size_t selector = 0;
             selector < m_common_parameter_ranges[mode].size(); ++selector) {
            const auto map_address = kCommonParameterRangeSelectorTableAddress +
                mode * kCommonParameterRangeSelectorCount + selector;
            const auto record = static_cast<std::size_t>(rom[map_address]);
            const auto record_address = kCommonParameterRangeRecordTableAddress +
                record * kCommonParameterRangeRecordBytes;
            if (!range_ok(rom.size(), record_address,kCommonParameterRangeRecordBytes)) {
                clear();
                error = "QS300 H8 common-parameter range record is outside SubCPU ROM";
                return false;
            }
            for (std::size_t parameter = 0;
                 parameter < kCommonParameterRangeParameterCount; ++parameter) {
                const auto address = record_address + parameter * 4U;
                const auto lower = static_cast<std::int16_t>(
                    signed_word(read_be16(rom,address)));
                const auto upper = static_cast<std::int16_t>(
                    signed_word(read_be16(rom,address+2U)));
                if (lower > upper) {
                    clear();
                    error = "QS300 H8 common-parameter range has lower bound above upper bound";
                    return false;
                }
                m_common_parameter_ranges[mode][selector][parameter] = {lower,upper};
            }
        }
    }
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

    const auto read_constant_index = [&](std::size_t address, std::uint8_t& value) {
        value = rom[address];
        return value < 0xC0U;
    };
    for (std::size_t i = 0; i < m_parameter2_register_indices.size(); ++i) {
        if (!read_constant_index(kParameter2RegisterIndexAddresses[i],
                                 m_parameter2_register_indices[i])) {
            clear();
            error = "QS300 H8 parameter-2 destination index is outside the constant bank";
            return false;
        }
    }
    for (std::size_t i = 0; i < m_parameter3_register_indices.size(); ++i) {
        if (!read_constant_index(kParameter3RegisterIndexAddresses[i],
                                 m_parameter3_register_indices[i])) {
            clear();
            error = "QS300 H8 parameter-3 destination index is outside the constant bank";
            return false;
        }
    }
    for (std::size_t i = 0; i < m_parameter4_offset_indices.size(); ++i) {
        const auto index = rom[kParameter4OffsetIndexAddress + i];
        if (index >= 0x40U) {
            clear();
            error = "QS300 H8 parameter-4 destination index is outside the offset bank";
            return false;
        }
        m_parameter4_offset_indices[i] = index;
    }
    m_parameter4_aux_constant_index = rom[kParameter4AuxConstantIndexAddress];
    if (m_parameter4_aux_constant_index >= 0xC0U) {
        clear();
        error = "QS300 H8 parameter-4 auxiliary constant index is outside the constant bank";
        return false;
    }
    for (std::size_t i = 0; i < m_parameter10_register_indices.size(); ++i) {
        if (!read_constant_index(kParameter10RegisterIndexAddress + i,
                                 m_parameter10_register_indices[i])) {
            clear();
            error = "QS300 H8 parameter-10 destination index is outside the constant bank";
            return false;
        }
    }

    const auto read_eq_map = [&](std::size_t source_address,
                                 std::size_t destination_address,
                                 Swp00H8MegEqRegisterMap& map) {
        std::array<bool,0xC0U> source_seen{};
        std::array<bool,0xC0U> destination_seen{};
        for (std::size_t i=0;i<kEqRegisterCount;++i) {
            const auto source=rom[source_address+i];
            const auto destination=rom[destination_address+i];
            if (source>=0xC0U || destination>=0xC0U ||
                source_seen[source] || destination_seen[destination])
                return false;
            source_seen[source]=true;
            destination_seen[destination]=true;
            map.source_constant_indices[i]=source;
            map.destination_constant_indices[i]=destination;
        }
        return true;
    };
    if(!read_eq_map(kEqLowSourceTableAddress,kEqLowDestinationTableAddress,
                    m_eq_low_band) ||
       !read_eq_map(kEqHighSourceTableAddress,kEqHighDestinationTableAddress,
                    m_eq_high_band)) {
        clear();
        error = "QS300 H8 EQ source/destination register map is duplicated or outside the constant bank";
        return false;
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
    m_scalar_parameter_register_index = 0U;
    m_phase_difference.fill(0U);
    m_wet_dry.fill(0U);
    m_common_parameter_ranges = {};
    for (auto& group : m_coefficient_groups)
        group.fill(0U);
    m_parameter2_register_indices.fill(0U);
    m_parameter3_register_indices.fill(0U);
    m_parameter4_offset_indices.fill(0U);
    m_parameter10_register_indices.fill(0U);
    m_parameter4_aux_constant_index = 0U;
    m_eq_low_band = {};
    m_eq_high_band = {};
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

bool Swp00H8MegParameterTransforms::family_c_22dfe_parameter0_value(
    std::uint8_t staged_parameter,
    Swp00H8MegConstantValue& value,
    std::string& error) const noexcept {
    value = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (staged_parameter >= m_scalar_parameter.size()) {
        error = "QS300 H8 Family-C sub-ID 0 scalar LUT index exceeds 127";
        return false;
    }

    // H8 0x22EA8 passes 0x6002A5 to 0x1F52E. The helper reads one
    // destination index via the pointer at 0x72F71 and the 16-bit value
    // from the scalar LUT at 0x6E6D4, then stages it for constant writer
    // 0x27732.
    value.constant_index = m_scalar_parameter_register_index;
    value.value = m_scalar_parameter[staged_parameter];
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


bool Swp00H8MegParameterTransforms::convert_parameter2_lfo_am_depth(
    std::uint8_t parameter, std::uint16_t& result, std::string& error) const noexcept {
    result=0U;
    error.clear();
    if(!m_ready) { error="QS300 H8 MEG transform tables are not loaded"; return false; }
    if(parameter>0x7FU) { error="QS300 H8 parameter-2 input exceeds 0x7F"; return false; }
    // H8 0x01F5FE: floor(parameter * 0x80 / 0x7F).
    result=static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(parameter)*0x80U)/0x7FU);
    return true;
}

bool Swp00H8MegParameterTransforms::convert_parameter3_pm_depth(
    std::uint8_t parameter, std::uint16_t& result, std::string& error) const noexcept {
    result=0U;
    error.clear();
    if(!m_ready) { error="QS300 H8 MEG transform tables are not loaded"; return false; }
    if(parameter>0x7FU) { error="QS300 H8 parameter-3 input exceeds 0x7F"; return false; }
    // H8 0x01BCFE: signed word multiply, arithmetic shift by four, low ten bits.
    const auto centered=static_cast<std::int32_t>(parameter)-0x40;
    const auto product=centered*0x7D;
    const auto shifted=arithmetic_shift_right(product,4U);
    result=static_cast<std::uint16_t>(shifted)&0x03FFU;
    return true;
}

bool Swp00H8MegParameterTransforms::parameter2_register_indices(
    std::array<std::uint8_t,4U>& indices, std::string& error) const noexcept {
    indices={}; error.clear();
    if(!m_ready) { error="QS300 H8 MEG transform tables are not loaded"; return false; }
    indices=m_parameter2_register_indices; return true;
}

bool Swp00H8MegParameterTransforms::parameter3_register_indices(
    std::array<std::uint8_t,2U>& indices, std::string& error) const noexcept {
    indices={}; error.clear();
    if(!m_ready) { error="QS300 H8 MEG transform tables are not loaded"; return false; }
    indices=m_parameter3_register_indices; return true;
}

bool Swp00H8MegParameterTransforms::parameter4_offset_register_indices(
    std::array<std::uint8_t,kParameter4OffsetIndexCount>& indices,
    std::string& error) const noexcept {
    indices={}; error.clear();
    if(!m_ready) { error="QS300 H8 MEG transform tables are not loaded"; return false; }
    indices=m_parameter4_offset_indices; return true;
}

bool Swp00H8MegParameterTransforms::parameter10_wet_dry_register_indices(
    std::array<std::uint8_t,kParameter10RegisterIndexCount>& indices,
    std::string& error) const noexcept {
    indices={}; error.clear();
    if(!m_ready) { error="QS300 H8 MEG transform tables are not loaded"; return false; }
    indices=m_parameter10_register_indices; return true;
}


bool Swp00H8MegParameterTransforms::family_c_22dfe_parameter1_values(
    std::uint16_t staged_word,
    std::array<Swp00H8MegConstantValue,kFamilyC22DfeParameter1WriteCount>& values,
    std::string& error) const noexcept {
    values = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }

    // 0x22EBC reads the low byte of 0x6002A6 and executes SHLL.B once.
    // The result is an 8-bit quantity, so the shift wraps before 0x1F5FE.
    const auto doubled = static_cast<std::uint8_t>(
        static_cast<std::uint8_t>(staged_word & 0x00FFU) << 1U);
    const auto converted = static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(doubled) * 0x80U) / 0x7FU);

    for (std::size_t i = 0; i < values.size(); ++i) {
        values[i].constant_index = m_parameter2_register_indices[i];
        values[i].value = converted;
    }
    return true;
}

bool Swp00H8MegParameterTransforms::family_c_22dfe_parameter2_values(
    std::uint16_t staged_word,
    std::array<Swp00H8MegConstantValue,kFamilyC22DfeParameter2WriteCount>& values,
    std::string& error) const noexcept {
    values = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }

    // 0x22F04 calls 0x1BD3A. The writer's table starts at 0x73056,
    // which is the reverse of the audit getter's read-site order 0x73057/56.
    const auto converted = centered_94_over_16(staged_word);
    values[0] = {m_parameter3_register_indices[1], converted};
    values[1] = {m_parameter3_register_indices[0], converted};
    return true;
}

bool Swp00H8MegParameterTransforms::family_c_22dfe_parameter3_values(
    std::uint16_t staged_word, std::uint16_t first_base,
    std::uint16_t second_base, std::uint16_t state_6002c0,
    std::uint16_t state_600056,
    std::array<Swp00H8MegOffsetValue,kFamilyC22DfeParameter3OffsetCount>& offsets,
    Swp00H8MegConstantValue& auxiliary_constant,
    std::string& error) const noexcept {
    offsets = {};
    auxiliary_constant = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (static_cast<std::size_t>(staged_word) >= m_phase_difference.size()) {
        error = "QS300 H8 Family-C sub-ID 3 phase LUT index exceeds 127";
        return false;
    }

    // 0x22F46 indexes the 16-bit phase LUT using the staged word, then calls
    // 0x1BD76: unsigned multiply by 0x468F followed by 12 arithmetic shifts.
    const auto phase = m_phase_difference[staged_word];
    const auto scaled = static_cast<std::uint16_t>(
        multiply_0x468f_shift_12(phase));

    const auto add = [](std::uint16_t base, std::uint16_t delta) noexcept {
        return static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(base) + static_cast<std::uint32_t>(delta));
    };

    // First offset base comes from index 0x7308B. H8 writes +1, +2,
    // +0x41 and +0x42 to the following four ROM-listed offset indexes.
    offsets[0] = {m_parameter4_offset_indices[1], add(first_base, add(scaled, 1U))};
    offsets[1] = {m_parameter4_offset_indices[2], add(first_base, add(scaled, 2U))};
    offsets[2] = {m_parameter4_offset_indices[3], add(first_base, add(scaled, 0x41U))};
    offsets[3] = {m_parameter4_offset_indices[4], add(first_base, add(scaled, 0x42U))};

    // The second base index is 0x73090. A runtime flag selects the value
    // written there; the following four offsets are based on its old shadow.
    const auto special_offset = state_6002c0 == 1U
        ? static_cast<std::uint16_t>(
              ((static_cast<std::uint16_t>(0xFFFFU - state_600056)) >> 1U) + 1U)
        : static_cast<std::uint16_t>(0U);
    offsets[4] = {m_parameter4_offset_indices[5], special_offset};
    offsets[5] = {m_parameter4_offset_indices[6], add(second_base, add(scaled, 1U))};
    offsets[6] = {m_parameter4_offset_indices[7], add(second_base, add(scaled, 2U))};
    offsets[7] = {m_parameter4_offset_indices[8], add(second_base, add(scaled, 0x41U))};
    offsets[8] = {m_parameter4_offset_indices[9], add(second_base, add(scaled, 0x42U))};

    // 0x23176/0x231BA writes zero to this constant when 0x6002C0==1,
    // otherwise it stages 0x0200.
    auxiliary_constant.constant_index = m_parameter4_aux_constant_index;
    auxiliary_constant.value = state_6002c0 == 1U ? 0U : 0x0200U;
    return true;
}

bool Swp00H8MegParameterTransforms::family_c_22dfe_parameter9_primary_values(
    std::uint8_t parameter,
    std::array<Swp00H8MegConstantValue,kFamilyC22DfeParameter9PrimaryWriteCount>& values,
    std::string& error) const noexcept {
    values = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (parameter > 0x80U) {
        error = "QS300 H8 Family-C sub-ID 9 primary wet/dry parameter exceeds 128";
        return false;
    }

    // ROM 0x72D42 is the IEEE-754 binary64 value 0.707945784
    // (0x3FE6A77DEAB3DFE3). H8 0x1BE72 converts the selected LUT integer
    // to binary64, multiplies by this constant using the 52-bit software
    // floating-point multiply (0x2A148), then 0x29E8C truncates it to int.
    constexpr double kH8PrimaryGain = 0.707945784;
    const auto inverse_index = static_cast<std::uint8_t>(0x80U - parameter);
    const auto scaled = static_cast<double>(m_wet_dry[inverse_index]) * kH8PrimaryGain;
    const auto converted = static_cast<std::uint16_t>(scaled);

    // The primary output is duplicated into entries 0 and 3 of the
    // six-element writer map at 0x730A4.
    values[0] = {m_parameter10_register_indices[0], converted};
    values[1] = {m_parameter10_register_indices[3], converted};
    return true;
}

bool Swp00H8MegParameterTransforms::family_c_22dfe_parameter9_secondary_values(
    std::uint8_t staged_index, std::uint16_t input_e0,
    std::uint16_t state_6002d6, std::uint8_t family_c_mode,
    std::uint8_t family_c_selector,
    std::array<Swp00H8MegConstantValue,kFamilyC22DfeParameter9SecondaryWriteCount>& values,
    std::size_t& value_count,
    std::string& error) const noexcept {
    values = {};
    value_count = 0U;
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (static_cast<std::size_t>(staged_index) >= m_wet_dry.size()) {
        error = "QS300 H8 Family-C sub-ID 9 wet/dry LUT index exceeds 128";
        return false;
    }
    if (family_c_mode > 2U || family_c_selector >= 23U) {
        error = "QS300 H8 Family-C sub-ID 9 coefficient selector is outside the audited table";
        return false;
    }

    // 0x256FC/0x2570C: if the incoming E0 argument and RAM 0x6002D6
    // are both zero, arithmetic-shift the selected LUT word once.
    // E0 is populated from RAM 0x6002C0 during factory initialization,
    // but normal part dispatch passes PartState byte +0x1D.
    auto wet_value = m_wet_dry[staged_index];
    if (state_6002d6 == 0U && input_e0 == 0U) {
        const auto signed_value = signed_word(wet_value);
        wet_value = static_cast<std::uint16_t>(
            signed_value >= 0 ? signed_value / 2
                              : -(((-signed_value) + 1) / 2));
    }

    std::int16_t converted = 0;
    if (!scale_family_c(family_c_mode, family_c_selector, wet_value,
                        converted, error)) {
        values = {};
        return false;
    }

    // ROM map 0x730A4..0x730A9: the second converted value always fills
    // entries +1 and +4.
    values[0] = {m_parameter10_register_indices[1],
                 static_cast<std::uint16_t>(converted)};
    values[1] = {m_parameter10_register_indices[4],
                 static_cast<std::uint16_t>(converted)};
    value_count = 2U;

    // H8 0x25766 skips +2/+5 for selectors <=4 and selector 0x14.
    if (family_c_selector > 4U && family_c_selector != 0x14U) {
        values[2] = {m_parameter10_register_indices[2],
                     static_cast<std::uint16_t>(converted)};
        values[3] = {m_parameter10_register_indices[5],
                     static_cast<std::uint16_t>(converted)};
        value_count = 4U;
    }
    return true;
}

bool Swp00H8MegParameterTransforms::common_parameter_range(
    std::uint8_t family_c_mode, std::uint8_t family_c_selector,
    std::uint8_t parameter, Swp00H8MegCommonParameterRange& range,
    std::string& error) const noexcept {
    range = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    if (family_c_mode >= kCommonParameterRangeModeCount ||
        family_c_selector >= kCommonParameterRangeSelectorCount ||
        parameter >= kCommonParameterRangeParameterCount) {
        error = "QS300 H8 common-parameter range selector is outside the ROM map";
        return false;
    }
    range = m_common_parameter_ranges[family_c_mode][family_c_selector][parameter];
    return true;
}

bool Swp00H8MegParameterTransforms::eq_register_map(
    bool high_band, Swp00H8MegEqRegisterMap& map,
    std::string& error) const noexcept {
    map = {};
    error.clear();
    if(!m_ready) {
        error = "QS300 H8 MEG transform tables are not loaded";
        return false;
    }
    map = high_band ? m_eq_high_band : m_eq_low_band;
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
