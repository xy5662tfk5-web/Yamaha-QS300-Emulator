#include "qs300/swp00_h8_global_meg_selector_resolver.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
void require_at(bool ok,int line) {
    if(!ok) {
        std::fprintf(stderr,"QS300 H8 global MEG selector test failed at line %d\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(ok) require_at((ok),__LINE__)
}

int main() {
    using namespace qs300;
    Swp00H8GlobalMegSelectorResolver resolver;
    Swp00H8GlobalMegSelectorInputs input{};
    Swp00H8GlobalMegSelectorResult result{};
    std::string error;

    // H8 0x100BC copies descriptor byte +0x04 without transformation and
    // does not itself request the 32-PartState recalculation loop.
    input.source=Swp00H8GlobalMegSelectorSource::VoiceDescriptorByte04;
    input.voice_descriptor_byte_04=0x57U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.selector_60FDBA==0x57U);
    REQUIRE(!result.refresh_all_32_part_contexts);
    REQUIRE(result.unsigned_product==0U);

    // H8 0x1514E: 0xA3 * 100 = 16300; signed / 128 => 127 (0x7F).
    input.source=Swp00H8GlobalMegSelectorSource::ScaledParameter611711;
    input.parameter_611711=100U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.unsigned_product==16300U);
    REQUIRE(result.signed_dividend==16300);
    REQUIRE(result.signed_quotient==127);
    REQUIRE(result.selector_60FDBA==0x7FU);
    REQUIRE(result.refresh_all_32_part_contexts);

    input.parameter_611711=0U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.selector_60FDBA==0U);
    REQUIRE(result.signed_quotient==0);

    // The H8 instructions sign-extend the 16-bit product before DIVXS.W.
    // Preserve this behavior above the signed 16-bit boundary too.
    input.parameter_611711=202U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.unsigned_product==32926U);
    REQUIRE(result.signed_dividend==-32610);
    REQUIRE(result.signed_quotient==-254);
    REQUIRE(result.selector_60FDBA==0x02U);

    return EXIT_SUCCESS;
}
