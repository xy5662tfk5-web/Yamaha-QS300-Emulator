#pragma once

#include "qs300/firmware_rom_set.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// Exact fixed-point operations recovered from QS300 H8 SubCPU routines.
// Yamaha-level parameter names are deliberately not inferred where the
// dispatch context has not yet established their meaning.
struct Swp00H8MegEqRegisterMap {
    std::array<std::uint8_t,3U> source_constant_indices{};
    std::array<std::uint8_t,3U> destination_constant_indices{};
};

// A ROM/firmware-resolved MEG constant value. This is a computed shadow value;
// it is not proof that the live H8 writer committed it to the physical DSP.
struct Swp00H8MegConstantValue {
    std::uint8_t constant_index{};
    std::uint16_t value{};
};

struct Swp00H8MegOffsetValue {
    std::uint8_t offset_index{};
    std::uint16_t value{};
};

struct Swp00H8MegCommonParameterRange {
    std::int16_t lower{};
    std::int16_t upper{};
};

class Swp00H8MegParameterTransforms final {
public:
    static constexpr std::size_t kRomBytes = 0x80000U;
    static constexpr std::size_t kFamilyACoefficients = 13U;
    static constexpr std::size_t kFamilyBCoefficients = 15U;
    static constexpr std::size_t kFamilyCCoefficients = 3U * 23U;
    static constexpr std::size_t kFamilyATableAddress = 0x702F6U;
    static constexpr std::size_t kFamilyBTableAddress = 0x70303U;
    static constexpr std::size_t kFamilyCTableAddress = 0x70312U;
    static constexpr std::size_t kScalarParameterTableAddress = 0x6E6D4U;
    static constexpr std::size_t kPhaseDifferenceTableAddress = 0x6F0FEU;
    static constexpr std::size_t kWetDryTableAddress = 0x6EEFAU;
    static constexpr std::size_t kScalarParameterEntries = 128U;
    static constexpr std::size_t kScalarParameterRegisterIndexAddress = 0x72F71U;
    static constexpr std::size_t kPhaseDifferenceEntries = 128U;
    static constexpr std::size_t kWetDryEntries = 129U;
    static constexpr std::size_t kCoefficientGroupCount = 4U;
    static constexpr std::size_t kCoefficientGroupWidth = 4U;
    static constexpr std::array<std::size_t, kCoefficientGroupCount>
        kCoefficientGroupAddresses{{0x72F97U,0x72F9BU,0x72F9FU,0x72FA3U}};
    static constexpr std::array<std::size_t,4U>
        kParameter2RegisterIndexAddresses{{0x72F86U,0x72F89U,0x72F8CU,0x72F8EU}};
    static constexpr std::array<std::size_t,2U>
        kParameter3RegisterIndexAddresses{{0x73057U,0x73056U}};
    static constexpr std::size_t kParameter4OffsetIndexAddress = 0x7308BU;
    static constexpr std::size_t kParameter4OffsetIndexCount = 10U;
    static constexpr std::size_t kParameter10RegisterIndexAddress = 0x730A4U;
    static constexpr std::size_t kParameter10RegisterIndexCount = 6U;
    static constexpr std::size_t kEqRegisterCount = 3U;
    static constexpr std::size_t kEqLowSourceTableAddress = 0x72F34U;
    static constexpr std::size_t kEqLowDestinationTableAddress = 0x72F3AU;
    static constexpr std::size_t kEqHighSourceTableAddress = 0x72F37U;
    static constexpr std::size_t kEqHighDestinationTableAddress = 0x72F3DU;
    static constexpr std::size_t kParameter4AuxConstantIndexAddress = 0x7309CU;
    static constexpr std::size_t kFamilyC22DfeParameter1WriteCount = 4U;
    static constexpr std::size_t kFamilyC22DfeParameter2WriteCount = 2U;
    static constexpr std::size_t kFamilyC22DfeParameter3OffsetCount = 9U;
    static constexpr std::size_t kFamilyC22DfeParameter9PrimaryWriteCount = 2U;
    static constexpr std::size_t kFamilyC22DfeParameter9SecondaryWriteCount = 4U;
    static constexpr std::size_t kCommonParameterRangeModeCount = 4U;
    static constexpr std::size_t kCommonParameterRangeSelectorCount = 23U;
    static constexpr std::size_t kCommonParameterRangeParameterCount = 10U;
    static constexpr std::size_t kCommonParameterRangeSelectorTableAddress = 0x297C0U;
    static constexpr std::size_t kCommonParameterRangeRecordTableAddress = 0x29224U;
    static constexpr std::size_t kCommonParameterRangeRecordBytes = 0x40U;

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    // H8 0x1F5FE: MULXU.W #0x80 followed by signed DIVXS.W #0x7F.
    static std::uint16_t unsigned_128_over_127(std::uint8_t value) noexcept;

    // H8 0x1F642: special endpoints, signed byte * 512 / 127, negate,
    // and mask to ten bits.
    static std::uint16_t bipolar_512_over_127(std::uint8_t value) noexcept;

    // H8 0x1BCFE/0x1BD3A: (value - 0x40) * coefficient, low-word
    // wrap, four arithmetic word shifts, then a 10-bit mask.
    static std::uint16_t centered_125_over_16(std::uint16_t value) noexcept;
    static std::uint16_t centered_94_over_16(std::uint16_t value) noexcept;

    // H8 0x1BD76 and 0x1BD9C fixed-point multiply paths.
    static std::uint32_t multiply_0x468f_shift_12(std::uint16_t value) noexcept;
    static std::int32_t multiply_0x70e5_high_word(std::uint16_t value) noexcept;

    // H8 0x1BDBA / 0x1BDF2 / 0x1BE2A: table byte * input word, low-word
    // result, six arithmetic right shifts. C table is mode*23 + selector.
    bool scale_family_a(std::uint8_t selector, std::uint16_t value,
                        std::int16_t& result, std::string& error) const noexcept;
    bool scale_family_b(std::uint8_t selector, std::uint16_t value,
                        std::int16_t& result, std::string& error) const noexcept;
    bool scale_family_c(std::uint8_t mode, std::uint8_t selector,
                        std::uint16_t value, std::int16_t& result,
                        std::string& error) const noexcept;

    // Static MEG ROM lookup tables from QS300-MEG-ROM-Table-Audit.json.
    // Each table is stored as big-endian 16-bit words in normalized SubCPU ROM.
    bool lookup_scalar_parameter(std::uint8_t index, std::uint16_t& result,
                                 std::string& error) const noexcept;
    bool family_c_22dfe_parameter0_value(std::uint8_t staged_parameter,
                                         Swp00H8MegConstantValue& value,
                                         std::string& error) const noexcept;
    bool lookup_phase_difference(std::uint8_t index, std::uint16_t& result,
                                 std::string& error) const noexcept;
    bool lookup_wet_dry(std::uint8_t index, std::uint16_t& result,
                       std::string& error) const noexcept;

    // H8 effect handler selectors: 0x45 uses groups 1..4 (rotary speaker),
    // 0x46 uses groups 1..2 (tremolo). Returned group IDs are 1-based.
    bool resolve_effect_handler_groups(
        std::uint8_t selector, std::array<std::uint8_t, kCoefficientGroupCount>& groups,
        std::uint8_t& group_count, std::string& error) const noexcept;
    bool coefficient_group_register_indices(
        std::uint8_t group, std::array<std::uint8_t, kCoefficientGroupWidth>& indices,
        std::string& error) const noexcept;

    // H8 Voice Common variation parameter conversions from the ROM audit.
    bool convert_parameter2_lfo_am_depth(std::uint8_t parameter,
                                         std::uint16_t& result,
                                         std::string& error) const noexcept;
    bool convert_parameter3_pm_depth(std::uint8_t parameter,
                                     std::uint16_t& result,
                                     std::string& error) const noexcept;
    bool parameter2_register_indices(std::array<std::uint8_t,4U>& indices,
                                     std::string& error) const noexcept;
    bool parameter3_register_indices(std::array<std::uint8_t,2U>& indices,
                                     std::string& error) const noexcept;
    bool parameter4_offset_register_indices(
        std::array<std::uint8_t,kParameter4OffsetIndexCount>& indices,
        std::string& error) const noexcept;
    bool parameter10_wet_dry_register_indices(
        std::array<std::uint8_t,kParameter10RegisterIndexCount>& indices,
        std::string& error) const noexcept;

    // H8 Family-C mode-0 handler 0x22DFE sub-parameter 1:
    // staged 0x6002A6 low byte is shifted left once (8-bit wrap), then
    // converted by 0x1F5FE and mapped through 0x72F86/89/8C/8E.
    bool family_c_22dfe_parameter1_values(
        std::uint16_t staged_word,
        std::array<Swp00H8MegConstantValue,kFamilyC22DfeParameter1WriteCount>& values,
        std::string& error) const noexcept;

    // H8 Family-C mode-0 handler 0x22DFE sub-parameter 2:
    // staged 0x6002A8 word is converted by 0x1BD3A (0x5E coefficient,
    // four arithmetic shifts, low ten bits) and mapped through 0x73056/57.
    bool family_c_22dfe_parameter2_values(
        std::uint16_t staged_word,
        std::array<Swp00H8MegConstantValue,kFamilyC22DfeParameter2WriteCount>& values,
        std::string& error) const noexcept;

    // H8 Family-C mode-0 handler 0x22DFE sub-ID 3. The caller supplies the
    // two existing offset-shadow base words and runtime 0x6002C0/0x600056 state.
    // Outputs are the nine offset words written through 0x27908 plus the
    // auxiliary constant value/index written through 0x27732.
    bool family_c_22dfe_parameter3_values(
        std::uint16_t staged_word, std::uint16_t first_base,
        std::uint16_t second_base, std::uint16_t state_6002c0,
        std::uint16_t state_600056,
        std::array<Swp00H8MegOffsetValue,kFamilyC22DfeParameter3OffsetCount>& offsets,
        Swp00H8MegConstantValue& auxiliary_constant,
        std::string& error) const noexcept;

    // Sub-ID 9 primary conversion path. H8 0x256A8..0x256BA indexes
    // the wet/dry LUT with (0x80 - parameter), then 0x1BE72 multiplies
    // the integer by the binary64 ROM constant 0x3FE6A77DEAB3DFE3 and
    // truncates the result to the integer shadow value.
    bool family_c_22dfe_parameter9_primary_values(
        std::uint8_t parameter,
        std::array<Swp00H8MegConstantValue,kFamilyC22DfeParameter9PrimaryWriteCount>& values,
        std::string& error) const noexcept;

    // Sub-ID 9 second conversion path. H8 0x256F8..0x257A6 selects
    // a wet/dry LUT word, optionally halves it, converts through 0x1BE2A
    // (Family-C coefficient * input, six arithmetic shifts), and stages
    // destinations 0x730A5/0x730A8 plus optional 0x730A6/0x730A9.
    bool family_c_22dfe_parameter9_secondary_values(
        std::uint8_t staged_index, std::uint16_t input_e0,
        std::uint16_t state_6002d6, std::uint8_t family_c_mode,
        std::uint8_t family_c_selector,
        std::array<Swp00H8MegConstantValue,kFamilyC22DfeParameter9SecondaryWriteCount>& values,
        std::size_t& value_count,
        std::string& error) const noexcept;

    // ROM path 0x28EF8 selects the 0x40-byte clamp record from
    // 0x297C0 + 23*mode + selector; H8 0x28F7C reads signed min/max
    // words at record + 4*parameter and +4*parameter+2.
    bool common_parameter_range(std::uint8_t family_c_mode,
                                std::uint8_t family_c_selector,
                                std::uint8_t parameter,
                                Swp00H8MegCommonParameterRange& range,
                                std::string& error) const noexcept;

    // Parameters 6/7 EQ are static source->destination register maps in ROM.
    // This exposes address routing only; it does not copy or synthesize words.
    bool eq_register_map(bool high_band, Swp00H8MegEqRegisterMap& map,
                         std::string& error) const noexcept;

    const std::array<std::uint8_t, kFamilyACoefficients>& family_a_table() const noexcept { return m_family_a; }
    const std::array<std::uint8_t, kFamilyBCoefficients>& family_b_table() const noexcept { return m_family_b; }
    const std::array<std::uint8_t, kFamilyCCoefficients>& family_c_table() const noexcept { return m_family_c; }
    const std::array<std::uint16_t, kScalarParameterEntries>& scalar_parameter_table() const noexcept { return m_scalar_parameter; }
    const std::array<std::uint16_t, kPhaseDifferenceEntries>& phase_difference_table() const noexcept { return m_phase_difference; }
    const std::array<std::uint16_t, kWetDryEntries>& wet_dry_table() const noexcept { return m_wet_dry; }

private:
    bool m_ready{};
    std::array<std::uint8_t, kFamilyACoefficients> m_family_a{};
    std::array<std::uint8_t, kFamilyBCoefficients> m_family_b{};
    std::array<std::uint8_t, kFamilyCCoefficients> m_family_c{};
    std::array<std::uint16_t, kScalarParameterEntries> m_scalar_parameter{};
    std::uint8_t m_scalar_parameter_register_index{};
    std::array<std::uint16_t, kPhaseDifferenceEntries> m_phase_difference{};
    std::array<std::uint16_t, kWetDryEntries> m_wet_dry{};
    std::array<std::array<std::array<Swp00H8MegCommonParameterRange,
        kCommonParameterRangeParameterCount>,kCommonParameterRangeSelectorCount>,
        kCommonParameterRangeModeCount> m_common_parameter_ranges{};
    std::array<std::array<std::uint8_t, kCoefficientGroupWidth>,
               kCoefficientGroupCount> m_coefficient_groups{};
    std::array<std::uint8_t,4U> m_parameter2_register_indices{};
    std::array<std::uint8_t,2U> m_parameter3_register_indices{};
    std::array<std::uint8_t,kParameter4OffsetIndexCount> m_parameter4_offset_indices{};
    std::array<std::uint8_t,kParameter10RegisterIndexCount> m_parameter10_register_indices{};
    std::uint8_t m_parameter4_aux_constant_index{};
    Swp00H8MegEqRegisterMap m_eq_low_band{};
    Swp00H8MegEqRegisterMap m_eq_high_band{};

    static std::int16_t multiply_word_and_shift_six(std::uint8_t coefficient,
                                                     std::uint16_t value) noexcept;
};

} // namespace qs300
