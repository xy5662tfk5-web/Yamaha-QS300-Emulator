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
}
int main() {
    using namespace qs300;
    std::vector<std::uint8_t> rom(0x80000U,0U);
    for(std::size_t i=0;i<128U;++i) {
        const auto scalar = i<=6U
            ? static_cast<std::uint16_t>(i*8U)
            : static_cast<std::uint16_t>(48U+((i-6U)*(886U-48U))/121U);
        const auto phase = i<=106U
            ? static_cast<std::uint16_t>((i*171U)/106U)
            : static_cast<std::uint16_t>(171U+((i-106U)*(500U-171U))/21U);
        put_be16(rom,0x6E6D4U+i*2U,scalar);
        put_be16(rom,0x6F0FEU+i*2U,phase);
    }
    rom[0x70303U+1U]=63U;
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
    Swp00H8MegFamilyBSelector1Applier applier;
    std::string error;
    REQUIRE(applier.load_normalized_subcpu(rom,error));

    Swp00MegFirmwareImage image{};
    image.ready=true;
    image.family_b_selector=1U;
    image.auxiliary.family_b[0]=6U; // 600285 -> scalar LUT[6] = 48
    image.auxiliary.family_b[1]=0x0036U; // 600287 -> SHLL.B -> 108
    image.auxiliary.family_b[2]=0x004DU; // 600288 -> centered output 76
    image.auxiliary.family_b[3]=0x006AU; // 60028A -> phase LUT[106] = 171
    image.auxiliary.family_b[14]=0U; // 6002A0 selects constant 0x0200 / offset base 0

    std::array<std::uint16_t,Swp00MegRegisterFile::kOffsetRegisterCount> offsets{};
    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> constants{};
    offsets[27U]=1000U;
    constants.fill(0x0555U);
    image.registers.load_words(offsets,constants,0U);

    Swp00H8FamilyBSelector1ApplyResult result{};
    REQUIRE(applier.apply(image,image.registers,result,error));
    REQUIRE(result.handled && !result.complete);
    REQUIRE(result.constant_words_written==9U);
    REQUIRE(result.offset_words_written==9U);
    REQUIRE(result.phase_lut_index==106U);
    const auto expectedPhase=static_cast<std::uint16_t>(
        Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(171U));
    REQUIRE(result.phase_increment==expectedPhase);

    std::uint16_t word=0U;
    REQUIRE(image.registers.read_constant_word(96U,word) && word==504U);
    REQUIRE(image.registers.read_constant_word(105U,word) && word==504U);
    REQUIRE(image.registers.read_constant_word(9U,word) && word==48U);
    REQUIRE(image.registers.read_constant_word(26U,word) && word==108U);
    REQUIRE(image.registers.read_constant_word(40U,word) && word==108U);
    REQUIRE(image.registers.read_constant_word(55U,word) && word==108U);
    REQUIRE(image.registers.read_constant_word(79U,word) && word==76U);
    REQUIRE(image.registers.read_constant_word(66U,word) && word==76U);
    REQUIRE(image.registers.read_constant_word(80U,word) && word==0x0200U);

    const std::uint16_t secondBase=0U;
    REQUIRE(image.registers.read_offset_word(22U,word) && word==secondBase);
    REQUIRE(image.registers.read_offset_word(9U,word) &&
            word==static_cast<std::uint16_t>(1000U+expectedPhase+1U));
    REQUIRE(image.registers.read_offset_word(10U,word) &&
            word==static_cast<std::uint16_t>(1000U+expectedPhase+2U));
    REQUIRE(image.registers.read_offset_word(14U,word) &&
            word==static_cast<std::uint16_t>(secondBase+expectedPhase+1U));
    REQUIRE(image.registers.read_offset_word(26U,word) &&
            word==static_cast<std::uint16_t>(secondBase+expectedPhase+0x42U));

    auto noOp=image;
    noOp.family_b_selector=2U;
    REQUIRE(applier.apply(noOp,noOp.registers,result,error));
    REQUIRE(!result.handled && result.constant_words_written==0U);
    return EXIT_SUCCESS;
}
