#include "qs300/swp00_h8_part_effect_command_dispatcher.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {
namespace {
bool range_ok(std::size_t size,std::size_t address,std::size_t length) noexcept {
    return address<=size && length<=size-address;
}

struct ExpectedHandler {
    std::uint8_t parameter_id;
    std::uint32_t normal_table_handler;
    std::uint32_t alternate_table_handler;
};

constexpr std::array<ExpectedHandler,5> kExpectedHandlers{{
    {0x59U,0x02F8AU,0x0306EU},
    {0x5AU,0x02EF2U,0x0306EU},
    {0x5BU,0x02F22U,0x02F22U},
    {0x5DU,0x02F9AU,0x02F9AU},
    {0x5EU,0x02F8AU,0x02F8AU}
}};
}

std::uint32_t Swp00H8PartEffectCommandDispatcher::read_be32(
    const std::vector<std::uint8_t>& rom,std::size_t address) noexcept {
    return (static_cast<std::uint32_t>(rom[address])<<24U) |
           (static_cast<std::uint32_t>(rom[address+1U])<<16U) |
           (static_cast<std::uint32_t>(rom[address+2U])<<8U) |
            static_cast<std::uint32_t>(rom[address+3U]);
}

bool Swp00H8PartEffectCommandDispatcher::load(
    const FirmwareRomSet& firmware,std::string& error) {
    if(!firmware.ready()) {
        clear();
        error="QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}

bool Swp00H8PartEffectCommandDispatcher::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,std::string& error) {
    clear();
    error.clear();
    if(rom.size()!=kRomBytes) {
        error="Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    if(!range_ok(rom.size(),kCodeAddress,kCodeBytes) ||
       !std::equal(kDispatchCode.begin(),kDispatchCode.end(),
                   rom.begin()+static_cast<std::ptrdiff_t>(kCodeAddress))) {
        error="QS300 H8 PartState command-dispatch instruction sequence mismatch";
        return false;
    }
    if(!range_ok(rom.size(),kNormalTableAddress,kTableEntries*4U) ||
       !range_ok(rom.size(),kAlternateTableAddress,kTableEntries*4U)) {
        error="QS300 H8 PartState command-handler table is outside SubCPU ROM";
        return false;
    }

    std::array<std::uint32_t,kTableEntries> normal{};
    std::array<std::uint32_t,kTableEntries> alternate{};
    for(std::size_t i=0;i<kTableEntries;++i) {
        normal[i]=read_be32(rom,kNormalTableAddress+i*4U);
        alternate[i]=read_be32(rom,kAlternateTableAddress+i*4U);
    }
    for(const auto& item:kExpectedHandlers) {
        if(normal[item.parameter_id]!=item.normal_table_handler ||
           alternate[item.parameter_id]!=item.alternate_table_handler) {
            error="QS300 H8 effect command handler pointer mismatch for parameter ID "+
                  std::to_string(item.parameter_id);
            return false;
        }
    }
    m_normal_handlers=normal;
    m_alternate_handlers=alternate;
    m_ready=true;
    return true;
}

void Swp00H8PartEffectCommandDispatcher::clear() noexcept {
    m_ready=false;
    m_normal_handlers.fill(0U);
    m_alternate_handlers.fill(0U);
}

bool Swp00H8PartEffectCommandDispatcher::parameter_for_handler(
    std::uint32_t address,Swp00H8PartEffectParameter& parameter) noexcept {
    switch(address) {
    case 0x02EF2U: parameter=Swp00H8PartEffectParameter::DryScale; return true;
    case 0x02F22U: parameter=Swp00H8PartEffectParameter::ReverbScale; return true;
    case 0x02F8AU: parameter=Swp00H8PartEffectParameter::VariationScale; return true;
    case 0x02F9AU: parameter=Swp00H8PartEffectParameter::ChorusScale; return true;
    default: return false;
    }
}

bool Swp00H8PartEffectCommandDispatcher::resolve(
    const Swp00H8PartEffectCommand& command,
    Swp00H8PartEffectCommandResult& result,std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 PartState command dispatcher is not validated against firmware";
        return false;
    }
    if(command.parameter_id>=kTableEntries) {
        error="QS300 H8 PartState parameter ID exceeds the 128-entry dispatch table";
        return false;
    }

    const auto index=static_cast<std::size_t>(command.parameter_id);
    result.parameter_id=command.parameter_id;
    result.parameter_group=command.parameter_group;
    result.handler_address=command.routing_flag_611f03==1U
        ? m_alternate_handlers[index]:m_normal_handlers[index];

    if(result.handler_address==kNoopHandler) {
        result.routed_to_noop=true;
        return true;
    }
    if(!parameter_for_handler(result.handler_address,result.parameter)) {
        error="QS300 H8 command resolves to a non-effect handler not modeled here";
        result={};
        return false;
    }
    return true;
}

bool Swp00H8PartEffectCommandDispatcher::dispatch(
    Swp00H8PartEffectState& part_state,const Swp00H8PartEffectCommand& command,
    const Swp00H8PartEffectMode& mode,Swp00H8PartEffectCommandResult& result,
    std::string& error) const noexcept {
    if(!resolve(command,result,error))
        return false;
    if(result.routed_to_noop)
        return true;
    if(!part_state.write(result.parameter,command.value,mode,result.write,error)) {
        result={};
        return false;
    }
    result.part_state_updated=true;
    return true;
}

} // namespace qs300
