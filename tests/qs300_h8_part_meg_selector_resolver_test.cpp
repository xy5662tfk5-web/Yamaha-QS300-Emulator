#include "qs300/swp00_h8_part_meg_selector_resolver.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
void require_at(bool ok,int line) {
    if(!ok) {
        std::fprintf(stderr,"QS300 H8 Part-MEG selector test failed at line %d\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(ok) require_at((ok),__LINE__)

void put_be32(qs300::Swp00H8PartMegSelectorInputs::PartStateRecord& state,
              std::size_t offset,std::uint32_t value) {
    state[offset]=static_cast<std::uint8_t>(value>>24U);
    state[offset+1U]=static_cast<std::uint8_t>(value>>16U);
    state[offset+2U]=static_cast<std::uint8_t>(value>>8U);
    state[offset+3U]=static_cast<std::uint8_t>(value);
}
}

int main() {
    using namespace qs300;
    Swp00H8PartMegSelectorResolver resolver;
    Swp00H8PartMegSelectorInputs input{};
    Swp00H8PartMegSelectorResult result{};
    std::string error;

    // The +0x07 != 0 branch uses +0x0B directly. Mode-tag route then sets
    // 0x60034B and calls 0x17C72; busy==0 allows 0x60034C + refresh.
    input.part_state[0x07U]=1U;
    input.part_state[0x0BU]=0x35U;
    input.part_state[0x7AU]=0x62U;
    input.part_state[0x10DU]=0x11U;
    input.global_mode_selector_611C43=0x11U;
    input.global_send_mode_611C42=0U;
    input.global_selector_60FDBA=0x7FU;
    input.update_busy_600344=0U;
    input.mode_600352=0x43U;
    input.source_6002A3=0x25U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.route==Swp00H8PartMegSelectorRoute::ModeTagMatch);
    REQUIRE(result.selector_60034B_written && result.selector_60034B==0x35U);
    REQUIRE(result.selector_60034C_setter_called && result.selector_60034C==0x62U);
    REQUIRE(result.selector_60034C_written && result.full_refresh_triggered);
    REQUIRE(result.part_state_offset_102_written &&
            result.part_state_offset_102_value==0x80U);
    REQUIRE(result.part_state_offset_102_written);
    REQUIRE(result.part_state_offset_102_value==0x80U);
    REQUIRE(result.part_state_offset_11E_written);
    REQUIRE(result.part_state_offset_11E_value==0x29U);
    REQUIRE(result.global_selector_incremented==0x80U);

    // The same route with busy==1 still calls 0x17C72, but its setter skips
    // the 0x60034C write and the full MEG refresh.
    input.update_busy_600344=1U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.selector_60034B_written);
    REQUIRE(result.selector_60034C_setter_called);
    REQUIRE(!result.selector_60034C_written && !result.full_refresh_triggered);

    // PartState+0x07==0 uses the descriptor lookup and the exact 16-bit
    // multiply/shift. (0x80-0x20)*0x7F*2 => high byte 0x5F.
    input={};
    put_be32(input.part_state,0xBEU,0x0038F980U);
    input.voice_descriptor_base=0x0038F980U;
    input.voice_descriptor[0x1EU]=0x20U;
    input.part_state[0x0BU]=0x7FU;
    input.part_state[0xE3U]=1U;
    input.global_gate_60FDC4=1U;
    input.part_state[0x7AU]=0x4AU;
    input.update_busy_600344=1U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.route==Swp00H8PartMegSelectorRoute::GlobalSpecialCondition);
    REQUIRE(result.selector_60034B==0x5FU);
    REQUIRE(result.selector_60034C==0x4AU);
    REQUIRE(result.selector_60034C_written && result.full_refresh_triggered);

    // Special route uses 0x1887E, whose busy test is the opposite of 0x17C72.
    input.update_busy_600344=0U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.selector_60034B_written);
    REQUIRE(!result.selector_60034C_written && !result.full_refresh_triggered);

    // A mismatched pointer cannot silently use a descriptor from another voice.
    input.voice_descriptor_base=0x0038F981U;
    REQUIRE(!resolver.resolve(input,result,error));
    REQUIRE(!error.empty());

    // Global send mode disables the mode-tag route unless special route wins.
    input={};
    input.part_state[0x07U]=1U;
    input.part_state[0x0BU]=3U;
    input.part_state[0x10DU]=9U;
    input.global_mode_selector_611C43=9U;
    input.global_send_mode_611C42=1U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.route==Swp00H8PartMegSelectorRoute::None);
    REQUIRE(!result.selector_60034B_written);
    REQUIRE(result.part_state_offset_102_written &&
            result.part_state_offset_102_value==0U);
    REQUIRE(result.part_state_offset_11E_written &&
            result.part_state_offset_11E_value==0U);

    input={};
    input.part_state[0x07U]=1U;
    input.part_state[0x0BU]=0x38U;
    input.part_state[0x0EU]=0U;
    input.part_state[0x0FU]=64U;
    input.part_state[0x10U]=72U;
    input.part_state[0x7AU]=0x45U;
    input.part_state[0x10DU]=0x22U;
    input.global_mode_selector_611C43=0x22U;
    input.global_send_mode_611C42=0U;
    input.global_selector_60FDBA=0x31U;
    input.mode_600352=0x43U;
    input.update_busy_600344=0U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.full_refresh_triggered);
    Swp00H8PartMegEffectInputs effect_inputs{};
    bool refresh_requested=false;
    REQUIRE(resolver.make_effect_refresh_inputs(
        input,result,effect_inputs,refresh_requested,error));
    REQUIRE(refresh_requested);
    REQUIRE(effect_inputs.reverb_scale_60034D==64U);
    REQUIRE(effect_inputs.chorus_scale_60034E==72U);
    REQUIRE(effect_inputs.parameter_60034F==0x40U);
    REQUIRE(effect_inputs.selector_60034B==0x38U);
    REQUIRE(effect_inputs.selector_60034C==0x45U);
    REQUIRE(effect_inputs.global_selector_60FDBA==0x31U);
    REQUIRE(effect_inputs.chorus_state_600373==1U);
    REQUIRE(effect_inputs.update_busy_600344==0U);

    input.update_busy_600344=1U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(!result.full_refresh_triggered);
    REQUIRE(resolver.make_effect_refresh_inputs(
        input,result,effect_inputs,refresh_requested,error));
    REQUIRE(!refresh_requested && effect_inputs.update_busy_600344==1U);
    REQUIRE(effect_inputs.chorus_state_600373==0U);
    REQUIRE(result.part_state_offset_102_value==0x80U);
    REQUIRE(result.part_state_offset_11E_value==0x0CU);

    // In a non-busy mode other than 0x43, H8 copies 0x6002A3.
    input.update_busy_600344=0U;
    input.mode_600352=0x42U;
    input.source_6002A3=0xA5U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.chorus_state_600373==0xA5U);

    // The H8 0x115A6 zero test clears R0 when PartState+0x7A is zero,
    // even if the first selector product had produced a nonzero result.
    input={};
    input.part_state[0x07U]=1U;
    input.part_state[0x0BU]=0x35U;
    input.part_state[0x7AU]=0U;
    input.part_state[0x10DU]=0x11U;
    input.global_mode_selector_611C43=0x11U;
    input.global_send_mode_611C42=0U;
    input.global_selector_60FDBA=0x7FU;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.part_state_offset_11E_written &&
            result.part_state_offset_11E_value==0U);

    // If R5H (PartState+0x0B) is zero, the first multiply is skipped and
    // the secondary +0x7A selector scales the global value directly.
    input.part_state[0x0BU]=0U;
    input.part_state[0x7AU]=1U;
    REQUIRE(resolver.resolve(input,result,error));
    REQUIRE(result.selector_60034B_candidate==0U);
    REQUIRE(result.part_state_offset_11E_value==0x02U);

    return EXIT_SUCCESS;
}
