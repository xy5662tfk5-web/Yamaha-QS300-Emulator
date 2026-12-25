#include "qs300/swp00_meg_processor.hpp"
#include "qs300/reference_voice_bank.hpp"
#include "qs300/swp00_h8_part_meg_effect_refresh.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require_at(bool condition, int line) {
    if (!condition) {
        std::fprintf(stderr, "QS300 MEG processor test failed at line %d\n", line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(condition) require_at((condition), __LINE__)

void write_word(qs300::Swp00MegRegisterFile& registers,
                std::uint16_t address, std::uint16_t value) {
    REQUIRE(registers.write_byte(address, static_cast<std::uint8_t>(value >> 8U)));
    REQUIRE(registers.write_byte(static_cast<std::uint16_t>(address + 1U),
                                 static_cast<std::uint8_t>(value & 0x00FFU)));
}
}

int main() {
    qs300::Swp00MegRegisterFile initial;
    // MEG dry-left uses constant 0xBE; dry-right uses constant 0x01.
    write_word(initial, 0x200U + 0xBEU * 2U, 0x0100U);
    write_word(initial, 0x200U + 0x01U * 2U, 0x0100U);

    qs300::Swp00MegProcessor live;
    qs300::Swp00MegProcessor control;
    REQUIRE(live.load_registers(initial));
    REQUIRE(control.load_registers(initial));
    REQUIRE(live.configured() && control.configured());

    qs300::Swp00ChannelBus input{};
    input.dry_left = 32768;
    input.dry_right = 16384;
    const auto before = live.process(input);
    REQUIRE(before.left != 0);
    REQUIRE(before.right != 0);

    // An identical mid-stream update must be observationally identical to
    // leaving the running processor untouched; no state reset is permitted.
    REQUIRE(live.update_registers(initial));
    for (int i = 0; i < 12; ++i) {
        const auto a = live.process(input);
        const auto b = control.process(input);
        REQUIRE(a.left == b.left);
        REQUIRE(a.right == b.right);
    }

    // A live constant update changes the next output sample without requiring
    // a reset/reload of the processor.
    auto changed = initial;
    write_word(changed, 0x200U + 0xBEU * 2U, 0x0200U);
    REQUIRE(live.update_registers(changed));
    const auto after = live.process(input);
    REQUIRE(after.left != control.process(input).left);
    REQUIRE(live.configured());

    // End-to-end bridge: commit the H8 shadow into the active profile and the
    // running renderer without reloading/resetting the MEG processor.
    std::vector<std::uint8_t> rom(0x80000U,0U);
    for(std::size_t i=0;i<128U;++i) {
        rom[0x2E582U+i]=static_cast<std::uint8_t>(255U-(i*255U)/127U);
        rom[0x705EEU+i]=static_cast<std::uint8_t>(255U-(i*255U)/127U);
        const auto value=static_cast<std::uint16_t>(512U-(i*512U)/127U);
        rom[0x7046EU+i*2U]=static_cast<std::uint8_t>(value>>8U);
        rom[0x7046EU+i*2U+1U]=static_cast<std::uint8_t>(value);
        rom[0x7056EU+i]=static_cast<std::uint8_t>(128U-i);
    }
    rom[0x7056EU]=0xFFU;
    rom[0x7056EU+1U]=0xFFU;
    rom[0x7056EU+128U]=0xFFU;

    qs300::Swp00H8PartMegEffectRefresh part_refresh;
    std::string error;
    REQUIRE(part_refresh.load_normalized_subcpu(rom,error));
    qs300::Swp00H8PartMegEffectInputs part_input{};
    part_input.reverb_scale_60034D=64U;
    part_input.chorus_scale_60034E=72U;
    part_input.parameter_60034F=64U;
    part_input.selector_60034B=80U;
    part_input.selector_60034C=90U;
    part_input.global_selector_60FDBA=100U;
    qs300::Swp00H8PartMegEffectShadow part_shadow{};
    REQUIRE(part_refresh.refresh_all(part_input,part_shadow,error));

    qs300::ReferenceVoiceRenderer renderer;
    REQUIRE(renderer.load_meg_registers(initial));
    qs300::Swp00H8PartMegEffectRegisterWriteResult bridge_result{};
    REQUIRE(renderer.apply_part_meg_effect_shadow(
        part_refresh,part_shadow,bridge_result,error));
    REQUIRE(bridge_result.words_written==6U && !bridge_result.skipped_not_updated);
    qs300::Swp00MegRegisterFile active_after;
    std::uint16_t meg_word=0U;
    REQUIRE(renderer.copy_active_meg_registers(active_after));
    REQUIRE(active_after.read_constant_word(24U,meg_word) &&
            meg_word==part_shadow.coefficient_600006);
    REQUIRE(active_after.read_constant_word(15U,meg_word) &&
            meg_word==part_shadow.coefficient_600008);
    REQUIRE(active_after.read_constant_word(20U,meg_word) &&
            meg_word==part_shadow.reverb_60000A);
    REQUIRE(active_after.read_constant_word(3U,meg_word) &&
            meg_word==part_shadow.chorus_60000E);

    // Partial Reverb update leaves the active Chorus coefficient untouched.
    part_input.reverb_scale_60034D=48U;
    REQUIRE(part_refresh.refresh_reverb(part_input,part_shadow,error));
    REQUIRE(renderer.apply_part_meg_reverb_shadow(
        part_refresh,part_shadow,bridge_result,error));
    REQUIRE(bridge_result.words_written==2U);
    REQUIRE(renderer.copy_active_meg_registers(active_after));
    REQUIRE(active_after.read_constant_word(20U,meg_word) &&
            meg_word==part_shadow.reverb_60000A);
    REQUIRE(active_after.read_constant_word(3U,meg_word) &&
            meg_word==part_shadow.chorus_60000E);

    // The H8 busy/no-update state must not touch the running image.
    part_shadow.updated=false;
    REQUIRE(renderer.apply_part_meg_effect_shadow(
        part_refresh,part_shadow,bridge_result,error));
    REQUIRE(bridge_result.skipped_not_updated && bridge_result.words_written==0U);

    qs300::Swp00H8PartMegSelectorInputs selector_input{};
    selector_input.part_state[0x07U]=1U;
    selector_input.part_state[0x0BU]=0x38U;
    selector_input.part_state[0x0EU]=64U;
    selector_input.part_state[0x0FU]=64U;
    selector_input.part_state[0x10U]=72U;
    selector_input.part_state[0x7AU]=0x45U;
    selector_input.part_state[0x10DU]=0x22U;
    selector_input.global_selector_60FDBA=0x31U;
    selector_input.global_send_mode_611C42=0U;
    selector_input.global_mode_selector_611C43=0x22U;
    selector_input.update_busy_600344=0U;
    selector_input.mode_600352=0x43U;
    qs300::Swp00H8PartMegSelectorResolver selector_resolver;
    qs300::Swp00H8PartMegSelectorResult selector_result{};
    qs300::Swp00H8PartMegEffectShadow live_shadow{};
    bool refresh_applied=false;
    REQUIRE(renderer.apply_h8_part_meg_refresh(
        selector_resolver,selector_input,part_refresh,
        selector_result,live_shadow,bridge_result,refresh_applied,error));
    REQUIRE(selector_result.route==qs300::Swp00H8PartMegSelectorRoute::ModeTagMatch);
    REQUIRE(refresh_applied && bridge_result.words_written==6U);
    REQUIRE(renderer.copy_active_meg_registers(active_after));
    REQUIRE(active_after.read_constant_word(20U,meg_word) &&
            meg_word==live_shadow.reverb_60000A);
    REQUIRE(active_after.read_constant_word(3U,meg_word) &&
            meg_word==live_shadow.chorus_60000E);

    // H8 0x11488 calls 0x114D8 for 32 contexts in ascending address order.
    std::array<qs300::Swp00H8PartMegSelectorInputs,
               qs300::ReferenceVoiceRenderer::kH8PartMegContextCount> contexts{};
    for(std::size_t i=0;i<contexts.size();++i) {
        contexts[i].part_state[0x07U]=1U;
        contexts[i].part_state[0x0BU]=static_cast<std::uint8_t>(0x30U+i);
        contexts[i].part_state[0x0EU]=64U;
        contexts[i].part_state[0x0FU]=64U;
        contexts[i].part_state[0x10U]=72U;
        contexts[i].part_state[0x7AU]=static_cast<std::uint8_t>(0x40U+i);
        contexts[i].part_state[0x10DU]=0x22U;
        contexts[i].global_selector_60FDBA=0x31U;
        contexts[i].global_send_mode_611C42=0U;
        contexts[i].global_mode_selector_611C43=0x22U;
        contexts[i].update_busy_600344=0U;
        contexts[i].mode_600352=0x43U;
    }
    contexts[0].part_state[0x10DU]=0x22U;
    contexts[1].part_state[0x10DU]=0x22U;
    contexts[2].part_state[0x10DU]=0x23U; // no matching mode-tag route
    std::array<qs300::Swp00H8PartMegSelectorResult,
               qs300::ReferenceVoiceRenderer::kH8PartMegContextCount> selector_results{};
    std::array<qs300::Swp00H8PartMegEffectShadow,
               qs300::ReferenceVoiceRenderer::kH8PartMegContextCount> shadows{};
    std::array<qs300::Swp00H8PartMegEffectRegisterWriteResult,
               qs300::ReferenceVoiceRenderer::kH8PartMegContextCount> writes{};
    std::size_t refreshes_applied=0U;
    REQUIRE(renderer.apply_h8_part_meg_refresh_all(
        selector_resolver,contexts,part_refresh,selector_results,
        shadows,writes,refreshes_applied,error));
    REQUIRE(refreshes_applied==31U);
    REQUIRE(selector_results[0].route==qs300::Swp00H8PartMegSelectorRoute::ModeTagMatch);
    REQUIRE(selector_results[1].route==qs300::Swp00H8PartMegSelectorRoute::ModeTagMatch);
    REQUIRE(selector_results[2].route==qs300::Swp00H8PartMegSelectorRoute::None);
    REQUIRE(contexts[0].part_state[0x102U]==0x80U);
    REQUIRE(contexts[1].part_state[0x102U]==0x80U);
    REQUIRE(contexts[2].part_state[0x102U]==selector_results[2].part_state_offset_102_value);
    REQUIRE(contexts[0].part_state[0x11EU]==selector_results[0].part_state_offset_11E_value);
    REQUIRE(contexts[1].part_state[0x11EU]==selector_results[1].part_state_offset_11E_value);
    REQUIRE(contexts[2].part_state[0x11EU]==selector_results[2].part_state_offset_11E_value);
    REQUIRE(renderer.copy_active_meg_registers(active_after));
    REQUIRE(active_after.read_constant_word(20U,meg_word) &&
            meg_word==shadows[31].reverb_60000A);

    // Full global source -> 0x60FDBA -> 0x11488 -> all 32 PartState routes.
    qs300::Swp00H8GlobalMegSelectorResolver global_resolver;
    qs300::Swp00H8GlobalMegSelectorInputs global_input{};
    global_input.source=qs300::Swp00H8GlobalMegSelectorSource::ScaledParameter611711;
    global_input.parameter_611711=100U; // signed quotient 127 (0x7F)
    qs300::Swp00H8GlobalMegSelectorResult global_result{};
    bool context_loop_entered=false;
    REQUIRE(renderer.apply_h8_global_meg_selector_refresh_all(
        global_resolver,global_input,selector_resolver,contexts,part_refresh,
        global_result,selector_results,shadows,writes,refreshes_applied,
        context_loop_entered,error));
    REQUIRE(global_result.selector_60FDBA==0x7FU);
    REQUIRE(global_result.refresh_all_32_part_contexts);
    REQUIRE(context_loop_entered && refreshes_applied==31U);
    for(const auto& context:contexts)
        REQUIRE(context.global_selector_60FDBA==0x7FU);
    REQUIRE(selector_results[0].global_selector_incremented==0x80U);
    REQUIRE(renderer.copy_active_meg_registers(active_after));
    REQUIRE(active_after.read_constant_word(20U,meg_word) &&
            meg_word==shadows[31].reverb_60000A);

    // 0x100BC's descriptor-copy path updates the global byte, but does not
    // call 0x11488. It must not rewrite the current live MEG image.
    std::uint16_t before_direct=0U;
    REQUIRE(active_after.read_constant_word(20U,before_direct));
    global_input={};
    global_input.source=qs300::Swp00H8GlobalMegSelectorSource::VoiceDescriptorByte04;
    global_input.voice_descriptor_byte_04=0x57U;
    REQUIRE(renderer.apply_h8_global_meg_selector_refresh_all(
        global_resolver,global_input,selector_resolver,contexts,part_refresh,
        global_result,selector_results,shadows,writes,refreshes_applied,
        context_loop_entered,error));
    REQUIRE(global_result.selector_60FDBA==0x57U);
    REQUIRE(!global_result.refresh_all_32_part_contexts);
    REQUIRE(!context_loop_entered && refreshes_applied==0U);
    for(const auto& context:contexts)
        REQUIRE(context.global_selector_60FDBA==0x57U);
    REQUIRE(renderer.copy_active_meg_registers(active_after));
    REQUIRE(active_after.read_constant_word(20U,meg_word) && meg_word==before_direct);

    return EXIT_SUCCESS;
}
