#include "qs300/swp00_h8_meg_factory_voice_applier.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"H8 MEG factory Voice applier test failed at line %d\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(x) require_at((x),__LINE__)

void put_be16(std::vector<std::uint8_t>& rom,std::size_t address,std::uint16_t value) {
    rom[address]=static_cast<std::uint8_t>(value>>8U);
    rom[address+1U]=static_cast<std::uint8_t>(value&0xFFU);
}

std::vector<std::uint8_t> make_rom() {
    using T=qs300::Swp00H8MegParameterTransforms;
    std::vector<std::uint8_t> rom(0x80000U,0U);
    for(std::size_t i=0;i<T::kFamilyACoefficients;++i) rom[T::kFamilyATableAddress+i]=static_cast<std::uint8_t>(i+1U);
    for(std::size_t i=0;i<T::kFamilyBCoefficients;++i) rom[T::kFamilyBTableAddress+i]=static_cast<std::uint8_t>(0x20U+i);
    for(std::size_t i=0;i<T::kFamilyCCoefficients;++i) rom[T::kFamilyCTableAddress+i]=static_cast<std::uint8_t>(0x40U+(i%23U));
    // Original QS300 Family-C mode 0 / selector 1 coefficient is 0x2D.
    rom[T::kFamilyCTableAddress+1U]=0x2DU;
    for(std::size_t i=0;i<T::kScalarParameterEntries;++i)
        put_be16(rom,T::kScalarParameterTableAddress+i*2U,static_cast<std::uint16_t>((886U*i)/127U));
    rom[T::kScalarParameterRegisterIndexAddress]=119U;
    for(std::size_t i=0;i<T::kPhaseDifferenceEntries;++i)
        put_be16(rom,T::kPhaseDifferenceTableAddress+i*2U,static_cast<std::uint16_t>((500U*i)/127U));
    for(std::size_t i=0;i<T::kWetDryEntries;++i)
        put_be16(rom,T::kWetDryTableAddress+i*2U,static_cast<std::uint16_t>((512U*i)/128U));

    for(std::size_t g=0;g<T::kCoefficientGroupCount;++g)
        for(std::size_t j=0;j<T::kCoefficientGroupWidth;++j)
            rom[T::kCoefficientGroupAddresses[g]+j]=static_cast<std::uint8_t>(g*4U+j);

    constexpr std::array<std::uint8_t,4U> p2{{1U,2U,3U,4U}};
    constexpr std::array<std::uint8_t,2U> p3{{5U,6U}};
    constexpr std::array<std::uint8_t,10U> p4{{1U,2U,3U,4U,5U,6U,7U,8U,9U,10U}};
    constexpr std::array<std::uint8_t,6U> p10{{178U,180U,181U,184U,185U,187U}};
    for(std::size_t i=0;i<p2.size();++i) rom[T::kParameter2RegisterIndexAddresses[i]]=p2[i];
    for(std::size_t i=0;i<p3.size();++i) rom[T::kParameter3RegisterIndexAddresses[i]]=p3[i];
    for(std::size_t i=0;i<p4.size();++i) rom[T::kParameter4OffsetIndexAddress+i]=p4[i];
    rom[T::kParameter4AuxConstantIndexAddress]=170U;
    for(std::size_t i=0;i<p10.size();++i) rom[T::kParameter10RegisterIndexAddress+i]=p10[i];

    constexpr std::array<std::uint8_t,3U> lowSource{{127U,126U,128U}};
    constexpr std::array<std::uint8_t,3U> lowDestination{{153U,152U,154U}};
    constexpr std::array<std::uint8_t,3U> highSource{{168U,167U,169U}};
    constexpr std::array<std::uint8_t,3U> highDestination{{156U,155U,157U}};
    for(std::size_t i=0;i<3U;++i) {
        rom[T::kEqLowSourceTableAddress+i]=lowSource[i];
        rom[T::kEqLowDestinationTableAddress+i]=lowDestination[i];
        rom[T::kEqHighSourceTableAddress+i]=highSource[i];
        rom[T::kEqHighDestinationTableAddress+i]=highDestination[i];
    }

    // Factory power-on defaults copied to 0x611C28. E0 for sub-ID 9 is +0x25;
    // 0x6002D6 is +0x1A.
    rom[qs300::Swp00H8MegFactoryVoiceApplier::kPowerOnFamilyCDefaultsAddress+
        qs300::Swp00H8MegFactoryVoiceApplier::kPowerOnInputE0Offset]=0x2EU;
    rom[qs300::Swp00H8MegFactoryVoiceApplier::kPowerOnFamilyCDefaultsAddress+
        qs300::Swp00H8MegFactoryVoiceApplier::kPowerOnState6002d6Offset]=0U;

    // Mode 0 selectors 4/5 map to record 1. Their parameter 9 range is 1..127.
    rom[T::kCommonParameterRangeSelectorTableAddress+4U]=1U;
    rom[T::kCommonParameterRangeSelectorTableAddress+5U]=1U;
    rom[T::kCommonParameterRangeSelectorTableAddress+8U]=1U;
    put_be16(rom,T::kCommonParameterRangeRecordTableAddress+
             T::kCommonParameterRangeRecordBytes+9U*4U,1U);
    put_be16(rom,T::kCommonParameterRangeRecordTableAddress+
             T::kCommonParameterRangeRecordBytes+9U*4U+2U,127U);
    return rom;
}
} // namespace

int main() {
    using namespace qs300;
    const auto rom=make_rom();
    Swp00H8MegFactoryVoiceApplier applier;
    std::string error;
    REQUIRE(applier.load_normalized_subcpu(rom,error));
    REQUIRE(applier.ready());
    REQUIRE(applier.power_on_runtime_state().input_e0==0x2EU);
    REQUIRE(applier.power_on_runtime_state().state_6002d6==0U);
    REQUIRE(applier.power_on_runtime_state().update_guard_600043==0U);
    REQUIRE(applier.power_on_runtime_state().update_state_600349==0U);

    std::array<std::uint16_t,Swp00MegRegisterFile::kOffsetRegisterCount> defaultOffsets{};
    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> defaultConstants{};
    defaultConstants.fill(500U);
    Swp00MegRegisterFile selector1Registers;
    selector1Registers.load_words(defaultOffsets,defaultConstants,0U);
    Swp00H8MegFactoryVoiceApplyResult selector1Result{};
    REQUIRE(applier.apply_family_c_selector1_default_pair(
        0U,1U,selector1Registers,selector1Result,error));
    REQUIRE(selector1Result.handled && selector1Result.constant_words_written==2U);
    std::uint16_t selector1Value=0U;
    REQUIRE(selector1Registers.read_constant_word(178U,selector1Value) && selector1Value==360U);
    REQUIRE(selector1Registers.read_constant_word(184U,selector1Value) && selector1Value==360U);
    REQUIRE(selector1Registers.read_constant_word(180U,selector1Value) && selector1Value==500U);
    REQUIRE(applier.apply_family_c_selector1_default_pair(
        0U,5U,selector1Registers,selector1Result,error));
    REQUIRE(!selector1Result.handled && selector1Result.constant_words_written==0U);

    FactoryNormalVoice voice{};
    voice.common_raw[0x1FU]=64U;
    std::array<std::uint16_t,Swp00MegRegisterFile::kOffsetRegisterCount> offsets{};
    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> constants{};
    constants.fill(500U);
    Swp00MegRegisterFile registers;
    registers.load_words(offsets,constants,0U);

    Swp00H8MegFactoryVoiceRuntimeState runtime{};
    Swp00H8MegFactoryVoiceApplyResult result{};
    REQUIRE(applier.apply_parameter9(voice,0U,5U,runtime,registers,result,error));
    REQUIRE(result.handled && !result.skipped_by_guard);
    REQUIRE(result.normalized_parameter9==64U && result.constant_words_written==6U);
    std::uint16_t value=0U;
    REQUIRE(registers.read_constant_word(178U,value) && value==181U);
    REQUIRE(registers.read_constant_word(184U,value) && value==181U);
    REQUIRE(registers.read_constant_word(180U,value) && value==138U);
    REQUIRE(registers.read_constant_word(185U,value) && value==138U);
    REQUIRE(registers.read_constant_word(181U,value) && value==138U);
    REQUIRE(registers.read_constant_word(187U,value) && value==138U);

    runtime.input_e0=1U;
    REQUIRE(applier.apply_parameter9(voice,0U,5U,runtime,registers,result,error));
    REQUIRE(registers.read_constant_word(180U,value) && value==276U);

    runtime={};
    runtime.update_guard_600043=1U;
    REQUIRE(applier.apply_parameter9(voice,0U,5U,runtime,registers,result,error));
    REQUIRE(result.handled && result.skipped_by_guard && result.constant_words_written==0U);
    REQUIRE(registers.read_constant_word(180U,value) && value==276U);

    runtime={};
    runtime.update_state_600349=1U;
    REQUIRE(applier.apply_parameter9(voice,0U,5U,runtime,registers,result,error));
    REQUIRE(result.skipped_by_guard && result.constant_words_written==0U);

    runtime={};
    registers.load_words(offsets,constants,0U);
    REQUIRE(applier.apply_parameter9(voice,0U,4U,runtime,registers,result,error));
    REQUIRE(result.handled && result.constant_words_written==6U);
    REQUIRE(registers.read_constant_word(180U,value) && value==136U);
    REQUIRE(registers.read_constant_word(181U,value) && value==500U);
    REQUIRE(registers.read_constant_word(187U,value) && value==500U);

    // The ROM-backed factory power-on E0=0x2E selects the unhalved LUT path.
    registers.load_words(offsets,constants,0U);
    REQUIRE(applier.apply_parameter9(
        voice,0U,5U,applier.power_on_runtime_state(),registers,result,error));
    REQUIRE(registers.read_constant_word(180U,value) && value==276U);

    REQUIRE(applier.apply_parameter9(voice,1U,5U,runtime,registers,result,error));
    REQUIRE(!result.handled && result.constant_words_written==0U);
    REQUIRE(registers.read_constant_word(180U,value) && value==276U);

    // Selector 8 has the same 1..127 range in ROM but dispatches to 0x2333A,
    // not 0x22DFE. Its profile must not receive the sub-ID-9 overlay.
    REQUIRE(applier.apply_parameter9(voice,0U,8U,runtime,registers,result,error));
    REQUIRE(!result.handled && result.constant_words_written==0U);
    REQUIRE(registers.read_constant_word(180U,value) && value==276U);
    return EXIT_SUCCESS;
}
