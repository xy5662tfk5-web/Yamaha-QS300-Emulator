#include "qs300/reference_voice_bank.hpp"
#include "qs300/swp00_h8_effect_runtime.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require_at(bool ok,int line) {
    if(!ok) {
        std::fprintf(stderr,"QS300 active PartState MEG bridge test failed at line %d\\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(ok) require_at((ok),__LINE__)

void put_be16(std::vector<std::uint8_t>& rom,std::size_t address,std::uint16_t value) {
    rom[address]=static_cast<std::uint8_t>(value>>8U);
    rom[address+1U]=static_cast<std::uint8_t>(value);
}
void copy_bytes(std::vector<std::uint8_t>& rom,std::size_t offset,
                const std::uint8_t* bytes,std::size_t length) {
    for(std::size_t i=0;i<length;++i) rom[offset+i]=bytes[i];
}

std::vector<std::uint8_t> make_rom() {
    using namespace qs300;
    std::vector<std::uint8_t> rom(0x80000U,0U);

    // The H8 PartState slot-map routines and queue field readers.
    constexpr std::array<std::uint8_t,88U> forward_code{{
        0x6AU,0x2CU,0x00U,0x61U,0x11U,0x32U,0x6AU,0xACU,
        0x00U,0x61U,0x1FU,0x03U,0x0CU,0x86U,0xE6U,0x0FU,
        0xACU,0x02U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,
        0x00U,0x10U,0xACU,0x04U,0x46U,0x06U,0x86U,0x10U,
        0x58U,0x00U,0x00U,0x06U,0xACU,0x03U,0x46U,0x02U,
        0xF6U,0x1FU,0x0CU,0x6CU,0x17U,0x54U,0x17U,0x74U,
        0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0x88U,
        0x6AU,0xACU,0x00U,0x61U,0x15U,0x61U,0x17U,0x54U,
        0x79U,0x0CU,0x01U,0x20U,0x52U,0xC4U,0x7AU,0x14U,
        0x00U,0x60U,0xC5U,0xAEU,0x01U,0x00U,0x6BU,0xA4U,
        0x00U,0x61U,0x15U,0x58U,0x6EU,0xC6U,0x01U,0x0DU
    }};
    constexpr std::array<std::uint8_t,30U> reverse_code{{
        0x5EU,0x02U,0xA3U,0xECU,0x7AU,0x06U,0x00U,0x60U,
        0xC5U,0xAEU,0x19U,0xDDU,0x0DU,0xD4U,0x17U,0xF4U,
        0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0xA8U,
        0x6EU,0xECU,0x01U,0x0DU,0x18U,0xCCU
    }};
    constexpr std::array<std::uint8_t,10U> queue_status{{
        0x17U,0x74U,0x78U,0x40U,0x6AU,0x28U,0x00U,0x61U,0x11U,0x32U
    }};
    constexpr std::array<std::uint8_t,8U> queue_data1{{
        0x78U,0x40U,0x6AU,0x20U,0x00U,0x61U,0x11U,0x32U
    }};
    constexpr std::array<std::uint8_t,8U> queue_data2{{
        0x78U,0x40U,0x6AU,0x29U,0x00U,0x61U,0x11U,0x32U
    }};
    constexpr std::array<std::uint8_t,8U> queue_tag{{
        0x78U,0x40U,0x6AU,0x2CU,0x00U,0x61U,0x11U,0x32U
    }};
    constexpr std::array<std::uint8_t,4U> extract{{0x0CU,0x86U,0xE6U,0x0FU}};
    copy_bytes(rom,0x24A0U,forward_code.data(),forward_code.size());
    copy_bytes(rom,0x10260U,reverse_code.data(),reverse_code.size());
    copy_bytes(rom,0x241AU,queue_status.data(),queue_status.size());
    copy_bytes(rom,0x2448U,queue_data1.data(),queue_data1.size());
    copy_bytes(rom,0x2482U,queue_data2.data(),queue_data2.size());
    copy_bytes(rom,0x249EU,queue_tag.data(),queue_tag.size());
    copy_bytes(rom,0x24ACU,extract.data(),extract.size());

    for(std::size_t i=0;i<32U;++i)
        rom[Swp00PartStateSlotMap::kTableOffset+i]=static_cast<std::uint8_t>(i);
    rom[Swp00PartStateSlotMap::kTableOffset]=1U; // MIDI channel 1 -> slot 1.
    for(std::size_t i=1;i<9U;++i)
        rom[Swp00PartStateSlotMap::kTableOffset+i]=static_cast<std::uint8_t>(i+1U);
    rom[Swp00PartStateSlotMap::kTableOffset+9U]=0U;
    for(std::size_t i=0;i<32U;++i)
        rom[Swp00PartStateSlotMap::kReverseTableOffset+
            rom[Swp00PartStateSlotMap::kTableOffset+i]]=static_cast<std::uint8_t>(i);

    // H8 Reverb/Chorus/Variation coefficient lookup tables.
    for(std::size_t i=0;i<128U;++i) {
        rom[Swp00H8PartMegEffectRefresh::kWetCurveAddress+i]=
            static_cast<std::uint8_t>(255U-(i*255U)/127U);
        rom[Swp00H8PartMegEffectRefresh::kSelectorCurveAddress+i]=
            static_cast<std::uint8_t>(255U-(i*255U)/127U);
        put_be16(rom,Swp00H8PartMegEffectRefresh::kCoefficientCurveAddress+i*2U,
                 static_cast<std::uint16_t>(512U-(i*512U)/127U));
    }
    for(std::size_t i=0;i<128U;++i)
        rom[Swp00H8PartMegEffectRefresh::kParameterCurveAddress+i]=
            static_cast<std::uint8_t>(128U-i);
    rom[Swp00H8PartMegEffectRefresh::kParameterCurveAddress]=0xFFU;
    rom[Swp00H8PartMegEffectRefresh::kParameterCurveAddress+1U]=0xFFU;
    rom[Swp00H8PartMegEffectRefresh::kParameterCurveAddress+128U]=0xFFU;
    return rom;
}

bool same_register_image(const qs300::Swp00MegRegisterFile& left,
                         const qs300::Swp00MegRegisterFile& right) {
    for(std::size_t i=0;i<qs300::Swp00MegRegisterFile::kOffsetRegisterCount;++i) {
        std::uint16_t a=0U,b=0U;
        if(!left.read_offset_word(i,a)||!right.read_offset_word(i,b)||a!=b) return false;
    }
    for(std::size_t i=0;i<qs300::Swp00MegRegisterFile::kConstantRegisterCount;++i) {
        std::uint16_t a=0U,b=0U;
        if(!left.read_constant_word(i,a)||!right.read_constant_word(i,b)||a!=b) return false;
    }
    return left.meg_control()==right.meg_control();
}
} // namespace

int main() {
    using namespace qs300;
    const auto rom=make_rom();
    std::string error;

    Swp00PartStateSlotMap slot_map;
    REQUIRE(slot_map.load_normalized_subcpu(rom,error));

    Swp00H8PartMegEffectRefresh refresh;
    REQUIRE(refresh.load_normalized_subcpu(rom,error));
    Swp00H8PartMegSelectorResolver selector_resolver;

    std::array<std::uint16_t,Swp00MegRegisterFile::kOffsetRegisterCount> offsets{};
    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> constants{};
    offsets.fill(0x0123U);
    constants.fill(0x0555U);
    Swp00MegRegisterFile initial_registers;
    initial_registers.load_words(offsets,constants,0U);

    ReferenceVoiceRenderer renderer;
    REQUIRE(renderer.load_meg_registers(initial_registers));
    REQUIRE(renderer.meg_configured());

    Swp00H8PartStateSnapshot snapshot{};
    snapshot.ready=true;
    // A neighboring PartState carries distinctive sentinels and must not be
    // consumed or modified by a MIDI event routed to channel 1 / slot 1.
    snapshot.records[0][0x102U]=0x22U;
    snapshot.records[0][0x11EU]=0x33U;

    auto& active_part=snapshot.records[1];
    active_part[0x07U]=1U;
    active_part[0x0BU]=127U;
    active_part[0x0EU]=120U;
    active_part[0x0FU]=127U;
    active_part[0x10U]=127U;
    active_part[0x7AU]=127U;
    active_part[0xE3U]=0U;
    active_part[0x10DU]=0x5AU;

    Swp00H8PartMegSelectorInputs runtime_context{};
    runtime_context.global_selector_60FDBA=127U;
    runtime_context.global_send_mode_611C42=0U;
    runtime_context.global_mode_selector_611C43=0x5AU;
    runtime_context.update_busy_600344=0U;
    runtime_context.mode_600352=0U;
    runtime_context.source_6002A3=0U;
    // This deliberately disagrees with snapshot.records[1]. The bridge must
    // take effect values from the selected current PartState, not this field.
    runtime_context.part_state[0x0FU]=1U;
    runtime_context.part_state[0x10U]=2U;

    Swp00PartStateSlotSelection selection{};
    Swp00H8PartMegSelectorResult selector_result{};
    Swp00H8PartMegEffectShadow shadow{};
    Swp00H8PartMegEffectRegisterWriteResult write_result{};
    bool refresh_applied=false;
    REQUIRE(renderer.apply_h8_part_meg_refresh_for_midi_part(
        slot_map,snapshot,0x90U,0U,runtime_context,selector_resolver,refresh,
        selection,selector_result,shadow,write_result,refresh_applied,error));

    REQUIRE(selection.slot_index==1U);
    REQUIRE(selection.state_address==Swp00PartStateSlotMap::state_address(1U));
    REQUIRE(selector_result.route==Swp00H8PartMegSelectorRoute::ModeTagMatch);
    REQUIRE(selector_result.selector_60034B==127U);
    REQUIRE(selector_result.selector_60034C==127U);
    REQUIRE(selector_result.selector_60034C_written);
    REQUIRE(refresh_applied && write_result.words_written==6U);
    REQUIRE(shadow.updated);
    REQUIRE(shadow.reverb_scale_60034D==127U);
    REQUIRE(shadow.chorus_scale_60034E==127U);
    REQUIRE(shadow.parameter_60034F==120U);

    // The +0x102/+0x11E H8 writes are persisted to the selected PartState.
    REQUIRE(snapshot.records[1][0x102U]==0x80U);
    REQUIRE(snapshot.records[1][0x11EU]==0x80U);
    REQUIRE(snapshot.records[0][0x102U]==0x22U);
    REQUIRE(snapshot.records[0][0x11EU]==0x33U);

    Swp00MegRegisterFile active_registers;
    REQUIRE(renderer.copy_active_meg_registers(active_registers));
    std::uint16_t word=0U;
    REQUIRE(active_registers.read_constant_word(24U,word) &&
            word==shadow.coefficient_600006);
    REQUIRE(active_registers.read_constant_word(15U,word) &&
            word==shadow.coefficient_600008);
    REQUIRE(active_registers.read_constant_word(20U,word) &&
            word==shadow.reverb_60000A);
    REQUIRE(active_registers.read_constant_word(21U,word) &&
            word==shadow.reverb_60000C);
    REQUIRE(active_registers.read_constant_word(3U,word) &&
            word==shadow.chorus_60000E);
    REQUIRE(active_registers.read_constant_word(6U,word) &&
            word==shadow.chorus_600010);
    REQUIRE(active_registers.read_constant_word(7U,word) && word==0x0555U);

    // A second event with the H8 busy guard active still preserves the
    // selector side effects, but performs no register update and leaves the
    // active DSP coefficient image untouched.
    const auto before_guard=active_registers;
    runtime_context.update_busy_600344=1U;
    refresh_applied=true;
    REQUIRE(renderer.apply_h8_part_meg_refresh_for_midi_part(
        slot_map,snapshot,0x90U,0U,runtime_context,selector_resolver,refresh,
        selection,selector_result,shadow,write_result,refresh_applied,error));
    REQUIRE(selector_result.selector_60034C_setter_called);
    REQUIRE(!selector_result.selector_60034C_written);
    REQUIRE(!refresh_applied);
    REQUIRE(write_result.words_written==0U);
    Swp00MegRegisterFile after_guard;
    REQUIRE(renderer.copy_active_meg_registers(after_guard));
    REQUIRE(same_register_image(before_guard,after_guard));

    // A snapshot without explicit provenance is rejected instead of guessed.
    auto not_ready=snapshot;
    not_ready.ready=false;
    refresh_applied=true;
    REQUIRE(!renderer.apply_h8_part_meg_refresh_for_midi_part(
        slot_map,not_ready,0x90U,0U,runtime_context,selector_resolver,refresh,
        selection,selector_result,shadow,write_result,refresh_applied,error));
    REQUIRE(!refresh_applied);

    // The runtime-backed entry point must reject a missing firmware/snapshot
    // instead of silently replacing the authoritative PartState with zeros.
    Swp00H8EffectRuntime missing_runtime;
    REQUIRE(!renderer.apply_h8_part_meg_refresh_for_midi_part(
        missing_runtime,0x90U,0U,runtime_context,selector_resolver,refresh,
        selection,selector_result,shadow,write_result,refresh_applied,error));
    REQUIRE(!refresh_applied);
    REQUIRE(!error.empty());
    return EXIT_SUCCESS;
}
