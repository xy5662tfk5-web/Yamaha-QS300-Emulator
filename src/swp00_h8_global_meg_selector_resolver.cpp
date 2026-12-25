#include "qs300/swp00_h8_global_meg_selector_resolver.hpp"

#include <cstdint>

namespace qs300 {

bool Swp00H8GlobalMegSelectorResolver::resolve(
    const Swp00H8GlobalMegSelectorInputs& input,
    Swp00H8GlobalMegSelectorResult& result,
    std::string& error) const {
    result={};
    error.clear();
    switch(input.source) {
    case Swp00H8GlobalMegSelectorSource::VoiceDescriptorByte04:
        // H8 0x100BC: MOV.B @(4:16,ER6),R3L; MOV.B R3L,@0x60FDBA.
        result.selector_60FDBA=input.voice_descriptor_byte_04;
        return true;

    case Swp00H8GlobalMegSelectorSource::ScaledParameter611711: {
        // H8 0x15158..0x15166:
        // R6 = unsigned_byte(0x611711) * 0xA3; sign-extend R6 to ER6;
        // signed divide ER6 by 0x80; store R6L as 0x60FDBA.
        result.unsigned_product=static_cast<std::uint16_t>(
            static_cast<std::uint16_t>(input.parameter_611711) * 0x00A3U);
        result.signed_dividend =
            (result.unsigned_product & 0x8000U)!=0U
                ? static_cast<std::int32_t>(result.unsigned_product)-0x10000
                : static_cast<std::int32_t>(result.unsigned_product);
        result.signed_quotient=result.signed_dividend/0x80;
        result.selector_60FDBA=static_cast<std::uint8_t>(
            static_cast<std::uint32_t>(result.signed_quotient)&0xFFU);
        result.refresh_all_32_part_contexts=true;
        return true;
    }
    }
    error="Unknown QS300 H8 global MEG selector source";
    return false;
}

} // namespace qs300
