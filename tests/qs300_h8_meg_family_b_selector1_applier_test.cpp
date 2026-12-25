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
        put_be16(rom,0x6E6D4U+i*2U,static_cast<std::uint16_t>(i*4U));
        put_be16(rom,0x6F0FEU+i*2U,static_cast<std::uint16_t>(i*10U));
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
    image.family_c_mode=0U;
    image.auxiliary.family_b[0]=7U; // 600285
    image.auxiliary.family_b[1]=10U; // 600287 -> SHLL.B -> 20
    image.auxiliary.family_b[2]=0x0040U; // 600288 -> centered value zero
    image.auxiliary.family_b[3]=3U; // 60028A -> phase LUT index 3, value 30
    image.auxiliary.family_b[14]=1U; // 6002A0 special path

    std::array<std::uint16_t,Swp00MegRegisterFile::kOffsetRegisterCount> offsets{};
    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> constants{};
    offsets[27U]=1000U;
    constants.fill(0x0555U);
    image.registers.load_words(offsets,constants,0U);

    Swp00H8MegFamilyCSelector1ApplyResult result{};
    REQUIRE(applier.apply(image,image.registers,result,error));
    REQUIRE(result.handled && !result.complete);
    REQUIRE(result.constant_words_written==9U);
    REQUIRE(result.offset_words_written==9U);
    REQUIRE(result.phase_lut_index==3U);
    const auto expectedPhase=static_cast<std::uint16_t>(
        Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(30U));
    REQUIRE(result.phase_increment==expectedPhase);

    std::uint16_t word=0U;
    REQUIRE(image.registers.read_constant_word(96U,word) && word==504U);
    REQUIRE(image.registers.read_constant_word(105U,word) && word==504U);
    REQUIRE(image.registers.read_constant_word(9U,word) && word==28U);
    REQUIRE(image.registers.read_constant_word(26U,word) && word==20U);
    REQUIRE(image.registers.read_constant_word(40U,word) && word==20U);
    REQUIRE(image.registers.read_constant_word(55U,word) && word==20U);
    REQUIRE(image.registers.read_constant_word(79U,word) && word==0U);
    REQUIRE(image.registers.read_constant_word(66U,word) && word==0U);
    REQUIRE(image.registers.read_constant_word(80U,word) && word==0U);

    const auto secondBase=static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(0x83F2U-0x6A34U-1U)>>1U)+1U);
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
