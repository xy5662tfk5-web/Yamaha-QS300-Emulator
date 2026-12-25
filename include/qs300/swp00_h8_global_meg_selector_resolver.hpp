#pragma once

#include <cstdint>
#include <string>

namespace qs300 {

enum class Swp00H8GlobalMegSelectorSource : std::uint8_t {
    VoiceDescriptorByte04,
    ScaledParameter611711
};

struct Swp00H8GlobalMegSelectorInputs {
    Swp00H8GlobalMegSelectorSource source{
        Swp00H8GlobalMegSelectorSource::VoiceDescriptorByte04};
    std::uint8_t voice_descriptor_byte_04{};
    std::uint8_t parameter_611711{};
};

struct Swp00H8GlobalMegSelectorResult {
    std::uint8_t selector_60FDBA{};
    std::uint16_t unsigned_product{};
    std::int32_t signed_dividend{};
    std::int32_t signed_quotient{};
    bool refresh_all_32_part_contexts{};
};

class Swp00H8GlobalMegSelectorResolver final {
public:
    // H8 0x100BC copies descriptor+0x04 into 0x60FDBA.
    // H8 0x1514E computes (signed16(0xA3 * 0x611711) / 0x80),
    // stores the low byte, then calls 0x11488 to update all 32 contexts.
    bool resolve(const Swp00H8GlobalMegSelectorInputs& input,
                 Swp00H8GlobalMegSelectorResult& result,
                 std::string& error) const;
};

} // namespace qs300
