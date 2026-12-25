#include "qs300/swp00_h8_meg_family_b_selector1_applier.hpp"
#include "qs300/swp00_h8_meg_parameter_transforms.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 Family-B selector-1 applier test failed at line %d\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(x) require_at((x),__LINE__)
void put_be16(std::vector<std::uint8_t>& rom,std::size_t address,std::uint16_t value) {
    rom[address]=static_cast<std::uint8_t>(value>>8U);
    rom[address+1U]=static_cast<std::uint8_t>(value&0xFFU);
}
void put_be32(std::vector<std::uint8_t>& rom,std::size_t address,std::uint32_t value) {
    rom[address]=static_cast<std::uint8_t>(value>>24U);
    rom[address+1U]=static_cast<std::uint8_t>((value>>16U)&0xFFU);
    rom[address+2U]=static_cast<std::uint8_t>((value>>8U)&0xFFU);
    rom[address+3U]=static_cast<std::uint8_t>(value&0xFFU);
}
}
int main() {
    using namespace qs300;
    std::vector<std::uint8_t> rom(0x80000U,0U);
    for(std::size_t i=0;i<128U;++i) {
        const auto scalar = i<=12U
            ? static_cast<std::uint16_t>(i*6U)
            : static_cast<std::uint16_t>(72U+((i-12U)*(886U-72U))/115U);
        const auto phase = i<=106U
            ? static_cast<std::uint16_t>((i*171U)/106U)
            : static_cast<std::uint16_t>(171U+((i-106U)*(500U-171U))/21U);
        put_be16(rom,0x6E6D4U+i*2U,scalar);
        put_be16(rom,0x6F0FEU+i*2U,phase);
    }
    rom[0x70303U+1U]=63U;
    // Exact SubCPU ROM values used by the factory power-on Family-B path:
    // sub-ID 5 uses A[28]=0.0356340371f; sub-ID 7 uses A[46]=0.2929231822f;
    // both use B[64]=1.0f.
    put_be32(rom,0x6E9FCU+28U*4U,0x3D11F4FFU);
    put_be32(rom,0x6E9FCU+46U*4U,0x3E95FA07U);
    put_be32(rom,0x6EA2AU+64U*4U,0x3F800000U);
    // Alternate sub-ID 7 branches map R1H=32/31 to curve-B indexes
    // 96/97, exercising both negative and positive residual carries.
    put_be32(rom,0x6EA2AU+96U*4U,0x3F400000U); // 0.75f
    put_be32(rom,0x6EA2AU+97U*4U,0x3FA66666U); // 1.29999995f
    rom[0x72F2EU]=61U; rom[0x72F2FU]=60U; rom[0x72F30U]=62U;
    rom[0x72F31U]=64U; rom[0x72F32U]=63U; rom[0x72F33U]=65U;
    rom[0x72F70U]=9U;
    rom[0x72F82U]=26U; rom[0x72F83U]=40U; rom[0x72F84U]=55U;
    rom[0x73054U]=79U; rom[0x73055U]=66U;
    rom[0x7309FU]=96U; rom[0x730A0U]=97U;
    rom[0x730A2U]=105U; rom[0x730A3U]=106U;
    rom[0x73081U]=27U;
    rom[0x73082U]=9U; rom[0x73083U]=10U;
    rom[0x73084U]=19U; rom[0x73085U]=20U;
    rom[0x73086U]=22U;
    rom[0x73087U]=14U; rom[0x73088U]=15U;
    rom[0x73089U]=25U; rom[0x7308AU]=26U;
    rom[0x7309BU]=80U;
    // These destination indexes carry the Family-A offset bias in the real
    // ROM map. The writer must apply it once, after using raw H8 shadow bases.
    for(const auto index:std::array<std::uint8_t,9U>{{9U,10U,14U,15U,19U,20U,22U,25U,26U}})
        rom[0x38C48U+index]=1U;
    Swp00H8MegFamilyBSelector1Applier applier;
    std::string error;
    REQUIRE(applier.load_normalized_subcpu(rom,error));

    Swp00MegFirmwareImage image{};
    image.ready=true;
    image.family_b_selector=12U; // ROM: type 0x41, index 8 -> selector 12
    image.family_b_mode=1U; // independent H8 RAM 0x60004E power-on mode
    image.auxiliary.family_b[0]=12U; // 600285 -> scalar LUT[12] = 72
    image.auxiliary.family_b[1]=0x0020U; // 600287 -> SHLL.B -> 64
    image.auxiliary.family_b[2]=0x0040U; // 600288 -> centered output 0
    image.auxiliary.family_b[3]=0U; // 60028A -> phase LUT[0] = 0
    image.auxiliary.family_b[5]=28U; // R1L for H8 sub-ID 5.
    image.auxiliary.family_b[6]=64U; // R1H for H8 sub-ID 5.
    image.auxiliary.family_b[7]=46U; // R1L for H8 sub-ID 7.
    image.auxiliary.family_b[8]=64U; // R1H for H8 sub-ID 7.
    image.auxiliary.family_b[14]=0U; // 6002A0 selects constant 0x0200 / offset base 0

    std::array<std::uint16_t,Swp00MegRegisterFile::kOffsetRegisterCount> offsets{};
    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> constants{};
    // Simulate loader output: physical offset register already has its
    // bias, while the parallel H8 RAM shadow remains the raw ROM word.
    offsets[27U]=static_cast<std::uint16_t>(1000U+0x6A34U);
    image.offset_shadow[27U]=1000U;
    constants.fill(0x0555U);
    image.registers.load_words(offsets,constants,0U);

    Swp00H8FamilyBSelector1ApplyResult result{};
    REQUIRE(applier.apply(image,image.registers,result,error));
    REQUIRE(result.handled && result.complete);
    REQUIRE(result.constant_words_written==15U);
    REQUIRE(result.offset_words_written==9U);
    REQUIRE(result.phase_lut_index==0U);
    const auto expectedPhase=static_cast<std::uint16_t>(
        Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(0U));
    REQUIRE(result.phase_increment==expectedPhase);

    std::uint16_t word=0U;
    REQUIRE(image.registers.read_constant_word(96U,word) && word==504U);
    REQUIRE(image.registers.read_constant_word(105U,word) && word==504U);
    REQUIRE(image.registers.read_constant_word(9U,word) && word==72U);
    REQUIRE(image.registers.read_constant_word(26U,word) && word==64U);
    REQUIRE(image.registers.read_constant_word(40U,word) && word==64U);
    REQUIRE(image.registers.read_constant_word(55U,word) && word==64U);
    REQUIRE(image.registers.read_constant_word(79U,word) && word==0U);
    REQUIRE(image.registers.read_constant_word(66U,word) && word==0U);
    REQUIRE(image.registers.read_constant_word(80U,word) && word==0x0200U);
    // H8 sub-ID 5: (1+A*B)/(1+A), (A*B-1)/(1+A), (1-A)/(1+A),
    // scaled through 1E24A and committed by 1FE62 to ROM map 72F31.
    REQUIRE(image.registers.read_constant_word(64U,word) && word==127U);
    REQUIRE(image.registers.read_constant_word(63U,word) && word==905U);
    REQUIRE(image.registers.read_constant_word(65U,word) && word==118U);
    // H8 sub-ID 7 (mode 3): factory inputs A=0.2929231822, B=1.0.
    // Three coefficients are committed through 72F2E -> indexes 61,60,62.
    REQUIRE(image.registers.read_constant_word(61U,word) && word==0U);
    REQUIRE(image.registers.read_constant_word(60U,word) && word==768U);
    REQUIRE(image.registers.read_constant_word(62U,word) && word==724U);

    constexpr std::uint16_t kH8Bias=0x6A34U;
    const std::uint16_t secondBase=0U;
    REQUIRE(image.registers.read_offset_word(22U,word) &&
            word==static_cast<std::uint16_t>(secondBase+kH8Bias));
    REQUIRE(image.registers.read_offset_word(9U,word) &&
            word==static_cast<std::uint16_t>(1000U+expectedPhase+1U+kH8Bias));
    REQUIRE(image.registers.read_offset_word(10U,word) &&
            word==static_cast<std::uint16_t>(1000U+expectedPhase+2U+kH8Bias));
    REQUIRE(image.registers.read_offset_word(14U,word) &&
            word==static_cast<std::uint16_t>(secondBase+expectedPhase+1U+kH8Bias));
    REQUIRE(image.registers.read_offset_word(26U,word) &&
            word==static_cast<std::uint16_t>(secondBase+expectedPhase+0x42U+kH8Bias));

    // Exercise the sub-ID 7 alternate table at 0x6EAFA and the
    // residual carry path: R1H=32 selects B[128-32]=B[96]=0.75.
    auto lowCurve=image;
    lowCurve.auxiliary.family_b[6]=32U; // sub-ID 5 alternate curve branch
    lowCurve.auxiliary.family_b[8]=32U; // sub-ID 7 alternate curve branch
    Swp00H8FamilyBSelector1ApplyResult lowResult{};
    REQUIRE(applier.apply(lowCurve,lowCurve.registers,lowResult,error));
    REQUIRE(lowResult.handled && lowResult.complete);
    REQUIRE(lowResult.constant_words_written==15U);
    // Sub-ID 5 low branch: (1+A)/(1+A*B), (A-1)/(1+A*B),
    // (1-A*B)/(1+A*B) -> signed 10-bit words 128, 904, 120.
    REQUIRE(lowCurve.registers.read_constant_word(64U,word) && word==128U);
    REQUIRE(lowCurve.registers.read_constant_word(63U,word) && word==904U);
    REQUIRE(lowCurve.registers.read_constant_word(65U,word) && word==120U);
    REQUIRE(lowCurve.registers.read_constant_word(61U,word) && word==31U);
    REQUIRE(lowCurve.registers.read_constant_word(60U,word) && word==801U);
    REQUIRE(lowCurve.registers.read_constant_word(62U,word) && word==724U);

    // Positive residual carry: R1H=31 selects B[97]=1.29999995.
    auto positiveCurve=image;
    positiveCurve.auxiliary.family_b[8]=31U;
    Swp00H8FamilyBSelector1ApplyResult positiveResult{};
    REQUIRE(applier.apply(positiveCurve,positiveCurve.registers,positiveResult,error));
    REQUIRE(positiveResult.handled && positiveResult.complete);
    REQUIRE(positiveResult.constant_words_written==15U);
    REQUIRE(positiveCurve.registers.read_constant_word(61U,word) && word==986U);
    REQUIRE(positiveCurve.registers.read_constant_word(60U,word) && word==729U);
    REQUIRE(positiveCurve.registers.read_constant_word(62U,word) && word==724U);

    auto noOp=image;
    noOp.family_b_mode=0U;
    REQUIRE(applier.apply(noOp,noOp.registers,result,error));
    REQUIRE(!result.handled && result.constant_words_written==0U);
    return EXIT_SUCCESS;
}
