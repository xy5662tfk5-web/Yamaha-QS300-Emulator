#include "qs300/swp00_h8_part_effect_command_dispatcher.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require(bool value) { if(!value) std::exit(EXIT_FAILURE); }
void put_be32(std::vector<std::uint8_t>& rom,std::size_t address,std::uint32_t value) {
    rom[address]=static_cast<std::uint8_t>(value>>24U);
    rom[address+1U]=static_cast<std::uint8_t>(value>>16U);
    rom[address+2U]=static_cast<std::uint8_t>(value>>8U);
    rom[address+3U]=static_cast<std::uint8_t>(value);
}
void copy(std::vector<std::uint8_t>& rom,std::size_t address,
          const std::vector<std::uint8_t>& bytes) {
    std::copy(bytes.begin(),bytes.end(),rom.begin()+static_cast<std::ptrdiff_t>(address));
}
void seed_part_state_setters(std::vector<std::uint8_t>& rom) {
    const std::vector<std::uint8_t> dry{
        0x0C,0x91,0x01,0x00,0x6B,0x20,0x00,0x61,0x15,0x58,0x6E,0x81,0x00,0x11
    };
    const std::vector<std::uint8_t> reverb{
        0x5E,0x02,0xA3,0xEC,0x0C,0x9E,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,
        0x6E,0xDE,0x00,0x13,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,0x6E,0x5D,
        0x00,0xE3,0xAD,0x01,0x46,0x08,0x0C,0xE8,0x5E,0x01,0x88,0xD2,0x40,0x32,
        0x6A,0x2D,0x00,0x61,0x1C,0x42,0x46,0x2A,0x01,0x00,0x6B,0x25,0x00,0x61,
        0x15,0x58,0x6E,0x5D,0x01,0x0D,0x6A,0x2C,0x00,0x61,0x1C,0x43,0x1C,0xCD,
        0x46,0x14,0x6A,0xAE,0x00,0x61,0x1C,0xD3,0x0C,0xE8,0x5E,0x01,0x7B,0x28,
        0xFD,0x01,0x6A,0xAD,0x00,0x61,0x1C,0xD2,0x5E,0x02,0xA3,0xCA,0x54,0x70
    };
    const std::vector<std::uint8_t> variation{
        0x0C,0x91,0x01,0x00,0x6B,0x20,0x00,0x61,0x15,0x58,0x6E,0x81,0x00,0x14
    };
    const std::vector<std::uint8_t> chorus{
        0x5E,0x02,0xA3,0xEC,0x0C,0x9E,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,
        0x6E,0xDE,0x00,0x12,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,0x6E,0x5D,
        0x00,0xE3,0xAD,0x01,0x46,0x08,0x0C,0xE8,0x5E,0x01,0x89,0x42,0x40,0x32,
        0x6A,0x2D,0x00,0x61,0x1C,0x42,0x46,0x2A,0x01,0x00,0x6B,0x25,0x00,0x61,
        0x15,0x58,0x6E,0x5D,0x01,0x0D,0x6A,0x2C,0x00,0x61,0x1C,0x43,0x1C,0xCD,
        0x46,0x14,0x6A,0xAE,0x00,0x61,0x1C,0xD4,0x0C,0xE8,0x5E,0x01,0x7B,0x96,
        0xFD,0x01,0x6A,0xAD,0x00,0x61,0x1C,0xD2,0x5E,0x02,0xA3,0xCA
    };
    using State=qs300::Swp00H8PartEffectState;
    copy(rom,State::kDrySetterAddress,dry);
    copy(rom,State::kReverbSetterAddress,reverb);
    copy(rom,State::kVariationSetterAddress,variation);
    copy(rom,State::kChorusSetterAddress,chorus);
}
}

int main() {
    using Dispatcher=qs300::Swp00H8PartEffectCommandDispatcher;
    using State=qs300::Swp00H8PartEffectState;
    std::vector<std::uint8_t> rom(Dispatcher::kRomBytes,0U);
    std::copy(Dispatcher::kDispatchCode.begin(),Dispatcher::kDispatchCode.end(),
              rom.begin()+static_cast<std::ptrdiff_t>(Dispatcher::kCodeAddress));
    seed_part_state_setters(rom);

    // Real table entries that target the four PartState setters. The rest
    // are filled with the firmware's inert handler for this focused fixture.
    for(std::size_t i=0;i<Dispatcher::kTableEntries;++i) {
        put_be32(rom,Dispatcher::kNormalTableAddress+i*4U,Dispatcher::kNoopHandler);
        put_be32(rom,Dispatcher::kAlternateTableAddress+i*4U,Dispatcher::kNoopHandler);
    }
    constexpr std::array<std::uint8_t,5> ids{{0x59U,0x5AU,0x5BU,0x5DU,0x5EU}};
    constexpr std::array<std::uint32_t,5> normal{{0x2F8AU,0x2EF2U,0x2F22U,0x2F9AU,0x2F8AU}};
    for(std::size_t i=0;i<ids.size();++i)
        put_be32(rom,Dispatcher::kNormalTableAddress+
            static_cast<std::size_t>(ids[i])*4U,normal[i]);
    put_be32(rom,Dispatcher::kAlternateTableAddress+0x5BU*4U,0x2F22U);
    put_be32(rom,Dispatcher::kAlternateTableAddress+0x5DU*4U,0x2F9AU);
    put_be32(rom,Dispatcher::kAlternateTableAddress+0x5EU*4U,0x2F8AU);

    Dispatcher dispatcher;
    std::string error;
    require(dispatcher.load_normalized_subcpu(rom,error));

    State part_state;
    require(part_state.load_normalized_subcpu(rom,error));
    std::vector<std::uint8_t> snapshot(State::kSnapshotBytes,0U);
    snapshot[0xE3U]=1U;
    snapshot[0x10DU]=3U;
    require(part_state.load_snapshot(snapshot,error));

    qs300::Swp00H8PartEffectMode mode{};
    mode.global_send_mode=0U;
    mode.global_mode_selector=3U;
    qs300::Swp00H8PartEffectCommandResult result{};

    qs300::Swp00H8PartEffectCommand command{0x5AU,25U,2U,0U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.handler_address==0x2EF2U && result.part_state_updated);
    require(result.parameter==qs300::Swp00H8PartEffectParameter::DryScale);
    require(result.write.part_state_offset==0x11U);
    auto scales=part_state.scales();
    require(scales.dry_scale==25U);

    command={0x5BU,71U,2U,0U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.handler_address==0x2F22U && result.part_state_updated);
    require(result.write.update==qs300::Swp00H8PartEffectUpdate::ReverbImmediate);
    scales=part_state.scales();
    require(scales.reverb_scale==71U);

    command={0x5DU,62U,2U,0U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.handler_address==0x2F9AU && result.part_state_updated);
    require(result.write.update==qs300::Swp00H8PartEffectUpdate::ChorusImmediate);
    scales=part_state.scales();
    require(scales.chorus_scale==62U);

    command={0x59U,88U,2U,0U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.handler_address==0x2F8AU && result.part_state_updated);
    require(result.write.part_state_offset==0x14U);

    command={0x5EU,89U,2U,0U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.handler_address==0x2F8AU && result.part_state_updated);
    scales=part_state.scales();
    require(scales.variation_scale==89U);

    // The 0x611F03==1 table suppresses IDs 0x59 and 0x5A, but retains 0x5B/0x5D/0x5E.
    command={0x59U,12U,2U,1U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.routed_to_noop && !result.part_state_updated);
    command={0x5AU,13U,2U,1U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.routed_to_noop && !result.part_state_updated);
    command={0x5BU,72U,2U,1U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.handler_address==0x2F22U && result.part_state_updated);
    command={0x5DU,63U,2U,1U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.handler_address==0x2F9AU && result.part_state_updated);
    command={0x5EU,90U,2U,1U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.handler_address==0x2F8AU && result.part_state_updated);

    command={0x5CU,99U,3U,0U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.routed_to_noop && !result.part_state_updated &&
            result.handler_address==Dispatcher::kNoopHandler);
    command.parameter_id=0x80U;
    require(!dispatcher.dispatch(part_state,command,mode,result,error));
    require(!error.empty());

    // Reverb/Chorus refresh routing remains in the setter model.
    snapshot[0xE3U]=0U;
    require(part_state.load_snapshot(snapshot,error));
    command={0x5BU,73U,2U,0U};
    require(dispatcher.dispatch(part_state,command,mode,result,error));
    require(result.write.update==qs300::Swp00H8PartEffectUpdate::ReverbMatchingModeRefresh);

    auto malformed=rom;
    put_be32(malformed,Dispatcher::kNormalTableAddress+0x5BU*4U,0x2EF2U);
    Dispatcher rejected;
    require(!rejected.load_normalized_subcpu(malformed,error));
    malformed=rom;
    malformed[Dispatcher::kCodeAddress+5U]^=1U;
    require(!rejected.load_normalized_subcpu(malformed,error));
    return EXIT_SUCCESS;
}
