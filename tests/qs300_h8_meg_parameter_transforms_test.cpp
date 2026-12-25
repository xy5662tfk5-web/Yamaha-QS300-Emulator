#include "qs300/swp00_h8_meg_parameter_transforms.hpp"

#include <cstddef>
#include <cstdint>
#include <array>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>
#include <array>

namespace {
void require_at(bool condition, int line) {
    if (!condition) {
        std::fprintf(stderr, "H8 MEG parameter transform test failed at line %d\\n", line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(condition) require_at((condition), __LINE__)
}

int main() {
    using qs300::Swp00H8MegParameterTransforms;
    REQUIRE(Swp00H8MegParameterTransforms::unsigned_128_over_127(0U) == 0U);
    REQUIRE(Swp00H8MegParameterTransforms::unsigned_128_over_127(1U) == 1U);
    REQUIRE(Swp00H8MegParameterTransforms::unsigned_128_over_127(63U) == 63U);
    REQUIRE(Swp00H8MegParameterTransforms::unsigned_128_over_127(64U) == 64U);
    REQUIRE(Swp00H8MegParameterTransforms::unsigned_128_over_127(127U) == 128U);
    REQUIRE(Swp00H8MegParameterTransforms::unsigned_128_over_127(255U) == 257U);

    REQUIRE(Swp00H8MegParameterTransforms::bipolar_512_over_127(0x00U) == 0U);
    REQUIRE(Swp00H8MegParameterTransforms::bipolar_512_over_127(0x01U) == 0x03FCU);
    REQUIRE(Swp00H8MegParameterTransforms::bipolar_512_over_127(0x7FU) == 0x0201U);
    REQUIRE(Swp00H8MegParameterTransforms::bipolar_512_over_127(0x80U) == 516U);
    REQUIRE(Swp00H8MegParameterTransforms::bipolar_512_over_127(0x81U) == 0x01FFU);
    REQUIRE(Swp00H8MegParameterTransforms::bipolar_512_over_127(0xFFU) == 4U);

    REQUIRE(Swp00H8MegParameterTransforms::centered_125_over_16(0U) == 524U);
    REQUIRE(Swp00H8MegParameterTransforms::centered_125_over_16(0x3FU) == 1016U);
    REQUIRE(Swp00H8MegParameterTransforms::centered_125_over_16(0x40U) == 0U);
    REQUIRE(Swp00H8MegParameterTransforms::centered_125_over_16(0x41U) == 7U);
    REQUIRE(Swp00H8MegParameterTransforms::centered_125_over_16(0x7FU) == 492U);

    REQUIRE(Swp00H8MegParameterTransforms::centered_94_over_16(0U) == 648U);
    REQUIRE(Swp00H8MegParameterTransforms::centered_94_over_16(0x3FU) == 1018U);
    REQUIRE(Swp00H8MegParameterTransforms::centered_94_over_16(0x40U) == 0U);
    REQUIRE(Swp00H8MegParameterTransforms::centered_94_over_16(0x7FU) == 370U);

    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(0U) == 0U);
    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(1U) == 4U);
    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(64U) == 282U);
    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(127U) == 560U);
    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(0xFFFFU) ==
            (static_cast<std::uint32_t>(0xFFFFU) * 0x468FU) / 4096U);

    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x70e5_high_word(0U) == 0);
    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x70e5_high_word(1U) == 0);
    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x70e5_high_word(3U) == 1);
    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x70e5_high_word(5U) == 2);
    REQUIRE(Swp00H8MegParameterTransforms::multiply_0x70e5_high_word(0xFFFFU) ==
            (static_cast<std::uint32_t>(0xFFFFU) * 0x70E5U >> 16U) >= 0x8000U
                ? static_cast<std::int32_t>((static_cast<std::uint32_t>(0xFFFFU) * 0x70E5U >> 16U) - 0x10000U)
                : static_cast<std::int32_t>(static_cast<std::uint32_t>(0xFFFFU) * 0x70E5U >> 16U));

    std::vector<std::uint8_t> rom(0x80000U, 0U);
    for (std::size_t i = 0; i < 13U; ++i) rom[0x702F6U + i] = static_cast<std::uint8_t>(i + 1U);
    for (std::size_t i = 0; i < 15U; ++i) rom[0x70303U + i] = static_cast<std::uint8_t>(0x20U + i);
    for (std::size_t i = 0; i < 69U; ++i) rom[0x70312U + i] = static_cast<std::uint8_t>(0x40U + i);

    const auto put_be16 = [&](std::size_t address, std::uint16_t value) {
        rom[address] = static_cast<std::uint8_t>(value >> 8U);
        rom[address + 1U] = static_cast<std::uint8_t>(value & 0xFFU);
    };
    for (std::size_t i = 0; i < Swp00H8MegParameterTransforms::kScalarParameterEntries; ++i)
        put_be16(0x6E6D4U + i * 2U, static_cast<std::uint16_t>((i * 886U) / 127U));
    for (std::size_t i = 0; i < Swp00H8MegParameterTransforms::kPhaseDifferenceEntries; ++i)
        put_be16(0x6F0FEU + i * 2U, static_cast<std::uint16_t>((i * 500U) / 127U));
    for (std::size_t i = 0; i < Swp00H8MegParameterTransforms::kWetDryEntries; ++i)
        put_be16(0x6EEFAU + i * 2U, static_cast<std::uint16_t>((i * 512U) / 128U));
    constexpr std::array<std::array<std::uint8_t,4>,4> coefficientGroups{{
        {{114U,113U,111U,115U}},
        {{124U,123U,122U,125U}},
        {{139U,138U,137U,140U}},
        {{144U,143U,142U,145U}}
    }};
    for (std::size_t group = 0; group < coefficientGroups.size(); ++group)
        for (std::size_t i = 0; i < coefficientGroups[group].size(); ++i)
            rom[Swp00H8MegParameterTransforms::kCoefficientGroupAddresses[group] + i] =
                coefficientGroups[group][i];
    constexpr std::array<std::uint8_t,4> parameter2Indices{{117U,133U,149U,165U}};
    constexpr std::array<std::uint8_t,2> parameter3Indices{{175U,171U}};
    constexpr std::array<std::uint8_t,10> parameter4Indices{{58U,40U,41U,51U,52U,59U,45U,46U,56U,57U}};
    constexpr std::array<std::uint8_t,6> parameter10Indices{{178U,180U,181U,184U,185U,187U}};
    for (std::size_t i=0;i<parameter2Indices.size();++i)
        rom[Swp00H8MegParameterTransforms::kParameter2RegisterIndexAddresses[i]]=parameter2Indices[i];
    for (std::size_t i=0;i<parameter3Indices.size();++i)
        rom[Swp00H8MegParameterTransforms::kParameter3RegisterIndexAddresses[i]]=parameter3Indices[i];
    for (std::size_t i=0;i<parameter4Indices.size();++i)
        rom[Swp00H8MegParameterTransforms::kParameter4OffsetIndexAddress+i]=parameter4Indices[i];
    rom[Swp00H8MegParameterTransforms::kParameter4AuxConstantIndexAddress]=170U;
    rom[Swp00H8MegParameterTransforms::kScalarParameterRegisterIndexAddress]=119U;
    // Synthetic Family-C mode 0 / selector 5 range record: parameter 9 is 1..127.
    rom[Swp00H8MegParameterTransforms::kCommonParameterRangeSelectorTableAddress+5U]=1U;
    write_be16(rom,Swp00H8MegParameterTransforms::kCommonParameterRangeRecordTableAddress+
                    1U*Swp00H8MegParameterTransforms::kCommonParameterRangeRecordBytes+
                    9U*4U,1U);
    write_be16(rom,Swp00H8MegParameterTransforms::kCommonParameterRangeRecordTableAddress+
                    1U*Swp00H8MegParameterTransforms::kCommonParameterRangeRecordBytes+
                    9U*4U+2U,127U);
    for (std::size_t i=0;i<parameter10Indices.size();++i)
        rom[Swp00H8MegParameterTransforms::kParameter10RegisterIndexAddress+i]=parameter10Indices[i];
    constexpr std::array<std::uint8_t,3> eqLowSource{{127U,126U,128U}};
    constexpr std::array<std::uint8_t,3> eqLowDestination{{153U,152U,154U}};
    constexpr std::array<std::uint8_t,3> eqHighSource{{168U,167U,169U}};
    constexpr std::array<std::uint8_t,3> eqHighDestination{{156U,155U,157U}};
    for(std::size_t i=0;i<3U;++i) {
        rom[Swp00H8MegParameterTransforms::kEqLowSourceTableAddress+i]=eqLowSource[i];
        rom[Swp00H8MegParameterTransforms::kEqLowDestinationTableAddress+i]=eqLowDestination[i];
        rom[Swp00H8MegParameterTransforms::kEqHighSourceTableAddress+i]=eqHighSource[i];
        rom[Swp00H8MegParameterTransforms::kEqHighDestinationTableAddress+i]=eqHighDestination[i];
    }

    Swp00H8MegParameterTransforms transforms;
    std::string error;
    std::int16_t scaled = 0;
    REQUIRE(!transforms.ready());
    REQUIRE(!transforms.scale_family_a(0U, 100U, scaled, error));
    REQUIRE(transforms.load_normalized_subcpu(rom, error));
    REQUIRE(transforms.ready());
    std::uint16_t lut_value = 0U;
    REQUIRE(transforms.lookup_scalar_parameter(0U, lut_value, error) && lut_value == 0U);
    REQUIRE(transforms.lookup_scalar_parameter(127U, lut_value, error) && lut_value == 886U);
    qs300::Swp00H8MegCommonParameterRange commonRange{};
    REQUIRE(transforms.common_parameter_range(0U,5U,9U,commonRange,error));
    REQUIRE(commonRange.lower==1 && commonRange.upper==127);
    REQUIRE(transforms.common_parameter_range(0U,0U,9U,commonRange,error));
    REQUIRE(commonRange.lower==0 && commonRange.upper==0);
    REQUIRE(!transforms.common_parameter_range(4U,0U,9U,commonRange,error));

    qs300::Swp00H8MegConstantValue scalarValue{};
    REQUIRE(transforms.family_c_22dfe_parameter0_value(0U,scalarValue,error));
    REQUIRE(scalarValue.constant_index==119U && scalarValue.value==0U);
    REQUIRE(transforms.family_c_22dfe_parameter0_value(127U,scalarValue,error));
    REQUIRE(scalarValue.constant_index==119U && scalarValue.value==886U);
    REQUIRE(!transforms.family_c_22dfe_parameter0_value(128U,scalarValue,error));
    REQUIRE(transforms.lookup_phase_difference(127U, lut_value, error) && lut_value == 500U);
    REQUIRE(transforms.lookup_wet_dry(0U, lut_value, error) && lut_value == 0U);
    REQUIRE(transforms.lookup_wet_dry(128U, lut_value, error) && lut_value == 512U);
    REQUIRE(transforms.convert_parameter2_lfo_am_depth(0U,lut_value,error) && lut_value==0U);
    REQUIRE(transforms.convert_parameter2_lfo_am_depth(127U,lut_value,error) && lut_value==128U);
    REQUIRE(!transforms.convert_parameter2_lfo_am_depth(128U,lut_value,error));
    REQUIRE(transforms.convert_parameter3_pm_depth(0U,lut_value,error) && lut_value==524U);
    REQUIRE(transforms.convert_parameter3_pm_depth(64U,lut_value,error) && lut_value==0U);
    REQUIRE(transforms.convert_parameter3_pm_depth(127U,lut_value,error) && lut_value==492U);
    REQUIRE(!transforms.convert_parameter3_pm_depth(128U,lut_value,error));
    std::array<std::uint8_t,4U> parameter2Out{};
    std::array<std::uint8_t,2U> parameter3Out{};
    std::array<std::uint8_t,10U> parameter4Out{};
    std::array<std::uint8_t,6U> parameter10Out{};
    REQUIRE(transforms.parameter2_register_indices(parameter2Out,error));
    REQUIRE(parameter2Out==parameter2Indices);
    REQUIRE(transforms.parameter3_register_indices(parameter3Out,error));
    REQUIRE(parameter3Out==parameter3Indices);
    REQUIRE(transforms.parameter4_offset_register_indices(parameter4Out,error));
    REQUIRE(parameter4Out==parameter4Indices);
    REQUIRE(transforms.parameter10_wet_dry_register_indices(parameter10Out,error));
    REQUIRE(parameter10Out==parameter10Indices);

    std::array<qs300::Swp00H8MegConstantValue,
               Swp00H8MegParameterTransforms::kFamilyC22DfeParameter1WriteCount> param1Values{};
    REQUIRE(transforms.family_c_22dfe_parameter1_values(0x0040U,param1Values,error));
    const std::array<std::uint8_t,4> param1Indices{{117U,133U,149U,165U}};
    for (std::size_t i=0;i<param1Values.size();++i) {
        REQUIRE(param1Values[i].constant_index==param1Indices[i]);
        REQUIRE(param1Values[i].value==129U);
    }
    REQUIRE(transforms.family_c_22dfe_parameter1_values(0x007FU,param1Values,error));
    for (const auto& value:param1Values) REQUIRE(value.value==256U);
    REQUIRE(transforms.family_c_22dfe_parameter1_values(0x1234U,param1Values,error));
    for (const auto& value:param1Values) REQUIRE(value.value==104U);

    std::array<qs300::Swp00H8MegConstantValue,
               Swp00H8MegParameterTransforms::kFamilyC22DfeParameter2WriteCount> param2Values{};
    REQUIRE(transforms.family_c_22dfe_parameter2_values(0x0040U,param2Values,error));
    REQUIRE(param2Values[0].constant_index==171U && param2Values[0].value==0U);
    REQUIRE(param2Values[1].constant_index==175U && param2Values[1].value==0U);
    REQUIRE(transforms.family_c_22dfe_parameter2_values(0x007FU,param2Values,error));
    REQUIRE(param2Values[0].value==370U && param2Values[1].value==370U);
    REQUIRE(transforms.family_c_22dfe_parameter2_values(0x0000U,param2Values,error));
    REQUIRE(param2Values[0].value==648U && param2Values[1].value==648U);

    std::array<qs300::Swp00H8MegOffsetValue,
               Swp00H8MegParameterTransforms::kFamilyC22DfeParameter3OffsetCount> phaseOffsets{};
    qs300::Swp00H8MegConstantValue phaseAux{};
    REQUIRE(transforms.family_c_22dfe_parameter3_values(
        64U,1000U,2000U,0U,100U,phaseOffsets,phaseAux,error));
    const std::array<std::uint8_t,9> phaseOffsetIndices{{40U,41U,51U,52U,59U,45U,46U,56U,57U}};
    const std::array<std::uint16_t,9> phaseOffsetValues{{2107U,2108U,2171U,2172U,0U,3107U,3108U,3171U,3172U}};
    for(std::size_t i=0;i<phaseOffsets.size();++i) {
        REQUIRE(phaseOffsets[i].offset_index==phaseOffsetIndices[i]);
        REQUIRE(phaseOffsets[i].value==phaseOffsetValues[i]);
    }
    REQUIRE(phaseAux.constant_index==170U && phaseAux.value==0x0200U);
    REQUIRE(transforms.family_c_22dfe_parameter3_values(
        64U,1000U,2000U,1U,100U,phaseOffsets,phaseAux,error));
    REQUIRE(phaseOffsets[4].offset_index==59U && phaseOffsets[4].value==32718U);
    REQUIRE(phaseAux.constant_index==170U && phaseAux.value==0U);
    REQUIRE(!transforms.family_c_22dfe_parameter3_values(
        128U,1000U,2000U,0U,100U,phaseOffsets,phaseAux,error));

    std::array<qs300::Swp00H8MegConstantValue,
               Swp00H8MegParameterTransforms::kFamilyC22DfeParameter9PrimaryWriteCount> param9Primary{};
    REQUIRE(transforms.family_c_22dfe_parameter9_primary_values(
        0U,param9Primary,error));
    REQUIRE(param9Primary[0].constant_index==178U && param9Primary[0].value==362U);
    REQUIRE(param9Primary[1].constant_index==184U && param9Primary[1].value==362U);
    REQUIRE(transforms.family_c_22dfe_parameter9_primary_values(
        64U,param9Primary,error));
    REQUIRE(param9Primary[0].value==181U && param9Primary[1].value==181U);
    REQUIRE(transforms.family_c_22dfe_parameter9_primary_values(
        128U,param9Primary,error));
    REQUIRE(param9Primary[0].value==0U && param9Primary[1].value==0U);
    REQUIRE(!transforms.family_c_22dfe_parameter9_primary_values(
        129U,param9Primary,error));

    std::array<qs300::Swp00H8MegConstantValue,
               Swp00H8MegParameterTransforms::kFamilyC22DfeParameter9SecondaryWriteCount> param9Values{};
    std::size_t param9Count=0U;
    REQUIRE(transforms.family_c_22dfe_parameter9_secondary_values(
        64U,0U,0U,0U,5U,param9Values,param9Count,error));
    REQUIRE(param9Count==4U);
    REQUIRE(param9Values[0].constant_index==180U);
    REQUIRE(param9Values[1].constant_index==185U);
    REQUIRE(param9Values[2].constant_index==181U);
    REQUIRE(param9Values[3].constant_index==187U);
    // Test ROM coefficient 0x45 and LUT[64]=256: halved value 128,
    // then the H8 low-word multiply and six arithmetic shifts -> 138.
    for(const auto& value:param9Values) REQUIRE(value.value==138U);
    REQUIRE(transforms.family_c_22dfe_parameter9_secondary_values(
        64U,1U,0U,0U,5U,param9Values,param9Count,error));
    REQUIRE(param9Count==4U);
    for(const auto& value:param9Values) REQUIRE(value.value==276U);
    REQUIRE(transforms.family_c_22dfe_parameter9_secondary_values(
        64U,0U,1U,0U,5U,param9Values,param9Count,error));
    REQUIRE(param9Count==4U);
    for(const auto& value:param9Values) REQUIRE(value.value==276U);
    REQUIRE(transforms.family_c_22dfe_parameter9_secondary_values(
        64U,0U,0U,0U,4U,param9Values,param9Count,error));
    REQUIRE(param9Count==2U);
    REQUIRE(param9Values[0].constant_index==180U && param9Values[1].constant_index==185U);
    REQUIRE(transforms.family_c_22dfe_parameter9_secondary_values(
        64U,0U,0U,0U,20U,param9Values,param9Count,error));
    REQUIRE(param9Count==2U);
    REQUIRE(!transforms.family_c_22dfe_parameter9_secondary_values(
        129U,0U,0U,0U,5U,param9Values,param9Count,error));

    qs300::Swp00H8MegEqRegisterMap eqMap{};
    REQUIRE(transforms.eq_register_map(false,eqMap,error));
    REQUIRE(eqMap.source_constant_indices==eqLowSource);
    REQUIRE(eqMap.destination_constant_indices==eqLowDestination);
    REQUIRE(transforms.eq_register_map(true,eqMap,error));
    REQUIRE(eqMap.source_constant_indices==eqHighSource);
    REQUIRE(eqMap.destination_constant_indices==eqHighDestination);
    std::array<std::uint8_t,4> groups{};
    std::uint8_t group_count = 0U;
    REQUIRE(transforms.resolve_effect_handler_groups(0x45U, groups, group_count, error));
    const std::array<std::uint8_t,4> rotaryGroups{{1U,2U,3U,4U}};
    const std::array<std::uint8_t,4> tremoloGroups{{1U,2U,0U,0U}};
    REQUIRE(group_count == 4U && groups == rotaryGroups);
    REQUIRE(transforms.resolve_effect_handler_groups(0x46U, groups, group_count, error));
    REQUIRE(group_count == 2U && groups == tremoloGroups);
    REQUIRE(!transforms.resolve_effect_handler_groups(0x44U, groups, group_count, error));
    REQUIRE(!error.empty());
    std::array<std::uint8_t,4> coefficient_indices{};
    REQUIRE(transforms.coefficient_group_register_indices(1U, coefficient_indices, error));
    const std::array<std::uint8_t,4> groupOne{{114U,113U,111U,115U}};
    const std::array<std::uint8_t,4> groupFour{{144U,143U,142U,145U}};
    REQUIRE(coefficient_indices == groupOne);
    REQUIRE(transforms.coefficient_group_register_indices(4U, coefficient_indices, error));
    REQUIRE(coefficient_indices == groupFour);
    REQUIRE(!transforms.coefficient_group_register_indices(0U, coefficient_indices, error));
    REQUIRE(!error.empty());
    REQUIRE(!transforms.lookup_scalar_parameter(128U, lut_value, error) && !error.empty());
    REQUIRE(!transforms.lookup_phase_difference(128U, lut_value, error) && !error.empty());
    REQUIRE(!transforms.lookup_wet_dry(129U, lut_value, error) && !error.empty());
    REQUIRE(transforms.scale_family_a(2U, 128U, scaled, error) && scaled == 6);
    REQUIRE(transforms.scale_family_b(4U, 128U, scaled, error) && scaled == 72);
    REQUIRE(transforms.scale_family_c(1U, 3U, 128U, scaled, error) && scaled == 180);
    REQUIRE(transforms.scale_family_a(12U, 5000U, scaled, error) && scaled == -9);
    REQUIRE(!transforms.scale_family_a(13U, 1U, scaled, error) && !error.empty());
    REQUIRE(!transforms.scale_family_b(15U, 1U, scaled, error) && !error.empty());
    REQUIRE(!transforms.scale_family_c(3U, 0U, 1U, scaled, error) && !error.empty());
    REQUIRE(!transforms.scale_family_c(2U, 23U, 1U, scaled, error) && !error.empty());

    put_be16(0x6F0FEU + 127U * 2U, 499U);
    REQUIRE(!Swp00H8MegParameterTransforms{}.load_normalized_subcpu(rom, error));
    auto malformed = rom;
    malformed.resize(0x7FFFFU);
    Swp00H8MegParameterTransforms rejected;
    REQUIRE(!rejected.load_normalized_subcpu(malformed, error));
    REQUIRE(!rejected.ready() && !error.empty());
    return EXIT_SUCCESS;
}
