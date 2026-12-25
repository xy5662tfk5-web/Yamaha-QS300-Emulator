#include "qs300/swp00_h8_part_meg_selector_resolver.hpp"

#include <cstddef>
#include <cstdint>

namespace qs300 {
namespace {
constexpr std::size_t kSelectorPartFlag = 0x07U;
constexpr std::size_t kSelectorPartScale = 0x0BU;
constexpr std::size_t kSelectorPartValue = 0x7AU;
constexpr std::size_t kSelectorPartVoiceDescriptorPointer = 0xBEU;
constexpr std::size_t kSelectorPartMegMode = 0xE3U;
constexpr std::size_t kSelectorPartModeTag = 0x10DU;
constexpr std::size_t kVoiceDescriptorSelector = 0x1EU;

// Exact H8 0x11588/0x115AE sequence. The unsigned 16x16 product is
// reduced through the low word, shifted once, then its carry fills the high
// byte via SUBX.B. The low byte that is ultimately written is bits 7..14 of
// the low product word; an all-zero result is replaced with word value 1.
std::uint16_t h8_selector_scale_word(std::uint16_t value,
                                     std::uint16_t global_selector) noexcept {
    const auto factor=static_cast<std::uint16_t>(value+1U);
    const auto product=static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(factor)*global_selector);
    const auto shifted=static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(product)<<1U);
    const auto high_byte=static_cast<std::uint8_t>(shifted>>8U);
    const auto carry=(product&0x8000U)!=0U;
    auto result=static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(carry?0xFFU:0U)<<8U) |
        static_cast<std::uint16_t>(high_byte));
    if(result==0U)
        result=1U;
    return result;
}

std::uint32_t read_be32(const std::array<std::uint8_t,0x120U>& bytes,
                        std::size_t offset) noexcept {
    return (static_cast<std::uint32_t>(bytes[offset])<<24U) |
           (static_cast<std::uint32_t>(bytes[offset+1U])<<16U) |
           (static_cast<std::uint32_t>(bytes[offset+2U])<<8U) |
           static_cast<std::uint32_t>(bytes[offset+3U]);
}
} // namespace

bool Swp00H8PartMegSelectorResolver::resolve(
    const Swp00H8PartMegSelectorInputs& input,
    Swp00H8PartMegSelectorResult& result,
    std::string& error) const {
    result={};
    error.clear();

    // 0x114E8..0x114F2 retains 0 for an unset global selector, otherwise
    // increments it as a 16-bit value. The full 16-bit value participates
    // in later post-refresh branches.
    result.global_selector_incremented=input.global_selector_60FDBA;
    if(result.global_selector_incremented!=0U)
        ++result.global_selector_incremented;

    // H8 0x28710: busy clears 0x600373; otherwise mode 0x43 forces one,
    // and all other modes copy 0x6002A3.
    if(input.update_busy_600344!=0U)
        result.chorus_state_600373=0U;
    else if(input.mode_600352==0x43U)
        result.chorus_state_600373=1U;
    else
        result.chorus_state_600373=input.source_6002A3;

    const auto part_flag=input.part_state[kSelectorPartFlag];
    std::uint8_t selector_34B=0U;
    if(part_flag!=0U) {
        // H8 0x11516: already-active selector path uses PartState+0x0B.
        selector_34B=input.part_state[kSelectorPartScale];
    } else {
        // H8 0x114FC..0x11510 follows PartState+0xBE, reads descriptor+0x1E,
        // computes (0x80 - descriptor[0x1E]) * PartState+0x0B, then SHLL.W
        // and takes the high byte as R5H.
        const auto pointer=read_be32(input.part_state,
                                     kSelectorPartVoiceDescriptorPointer);
        if(pointer==0U || pointer!=input.voice_descriptor_base) {
            error="QS300 H8 selector route needs the voice descriptor referenced by PartState+0xBE";
            return false;
        }
        const auto descriptor_value=input.voice_descriptor[kVoiceDescriptorSelector];
        const auto inverse=static_cast<std::uint8_t>(0x80U-descriptor_value);
        const auto product=static_cast<std::uint16_t>(
            static_cast<std::uint16_t>(inverse) *
            static_cast<std::uint16_t>(input.part_state[kSelectorPartScale]));
        const auto shifted=static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(product)<<1U);
        selector_34B=static_cast<std::uint8_t>(shifted>>8U);
    }

    result.selector_60034B_candidate=selector_34B;

    const bool special_route=
        input.global_gate_60FDC4==1U &&
        input.part_state[kSelectorPartMegMode]==1U &&
        part_flag==0U;
    const bool mode_tag_route=!special_route &&
        input.global_send_mode_611C42==0U &&
        input.part_state[kSelectorPartModeTag]==
            input.global_mode_selector_611C43;

    if(special_route || mode_tag_route) {
        result.route=special_route
            ? Swp00H8PartMegSelectorRoute::GlobalSpecialCondition
            : Swp00H8PartMegSelectorRoute::ModeTagMatch;
        result.selector_60034B=selector_34B;
        result.selector_60034C=input.part_state[kSelectorPartValue];
        result.selector_60034B_written=true;
        result.selector_60034C_setter_called=true;
        result.part_state_offset_102_written=true;
        result.part_state_offset_102_value=0x80U;

        // 0x1887E writes 0x60034C only for busy==1, 0x17C72 only
        // for busy==0. Both calls are reached after the +0x102=0x80 store.
        result.selector_60034C_written = special_route
            ? input.update_busy_600344==1U
            : input.update_busy_600344==0U;
        result.full_refresh_triggered=result.selector_60034C_written;
    }

    if(special_route) {
        // H8 0x1154A branches straight to 0x115DC. It bypasses the
        // selector scaling below and copies the incremented global selector
        // low byte directly to PartState+0x11E.
        result.part_state_offset_11E_written=true;
        result.part_state_offset_11E_value=
            static_cast<std::uint8_t>(result.global_selector_incremented);
        return true;
    }

    // H8 0x1157C..0x115C2. If R0 starts nonzero, first scale R5H+1 by
    // the incremented global selector. If the PartState+0x7A selector is
    // nonzero and the first R0 is still nonzero, its second scale replaces
    // the first result. All multiply/shift operations are 16-bit H8 words.
    auto post_selector=result.global_selector_incremented;
    if(post_selector!=0U) {
        if(selector_34B!=0U)
            post_selector=h8_selector_scale_word(selector_34B,post_selector);
        if(post_selector!=0U) {
            const auto secondary=input.part_state[kSelectorPartValue];
            if(secondary!=0U)
                post_selector=h8_selector_scale_word(secondary,post_selector);
            else
                post_selector=0U; // H8 0x115A6 branches to SUB.W R0,R0.
        }
    }

    const auto post_byte=static_cast<std::uint8_t>(post_selector);
    // If the mode-tag route matched, the earlier +0x102=0x80 store remains
    // in place; otherwise 0x115D8 writes the post-selector result there.
    if(input.global_send_mode_611C42!=0U ||
       input.part_state[kSelectorPartModeTag]!=input.global_mode_selector_611C43) {
        result.part_state_offset_102_written=true;
        result.part_state_offset_102_value=post_byte;
    }
    result.part_state_offset_11E_written=true;
    result.part_state_offset_11E_value=post_byte;
    return true;
}

bool Swp00H8PartMegSelectorResolver::make_effect_refresh_inputs(
    const Swp00H8PartMegSelectorInputs& input,
    const Swp00H8PartMegSelectorResult& selector,
    Swp00H8PartMegEffectInputs& effect_inputs,
    bool& refresh_requested,
    std::string& error) const {
    effect_inputs={};
    refresh_requested=false;
    error.clear();
    if(!selector.selector_60034B_written ||
       !selector.selector_60034C_setter_called) {
        error="QS300 H8 0x114D8 did not select a Part-MEG full-refresh setter";
        return false;
    }
    effect_inputs.reverb_scale_60034D=input.part_state[0x0FU];
    effect_inputs.chorus_scale_60034E=input.part_state[0x10U];
    effect_inputs.parameter_60034F=input.part_state[0x0EU];
    if(effect_inputs.parameter_60034F==0U)
        effect_inputs.parameter_60034F=0x40U;
    effect_inputs.selector_60034B=selector.selector_60034B;
    effect_inputs.selector_60034C=selector.selector_60034C;
    effect_inputs.global_selector_60FDBA=input.global_selector_60FDBA;
    effect_inputs.chorus_state_600373=selector.chorus_state_600373;
    effect_inputs.update_busy_600344=input.update_busy_600344;
    refresh_requested=selector.full_refresh_triggered;
    return true;
}

} // namespace qs300
