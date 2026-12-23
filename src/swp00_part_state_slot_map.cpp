#include "qs300/swp00_part_state_slot_map.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
namespace qs300 { namespace {
bool fail(std::string& error,const std::string& message){error=message;return false;}
constexpr std::array<std::uint8_t,88> kPartStateSlotRoutine{{0x6AU,0x2CU,0x00U,0x61U,0x11U,0x32U,0x6AU,0xACU,0x00U,0x61U,0x1FU,0x03U,0x0CU,0x86U,0xE6U,0x0FU,0xACU,0x02U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x10U,0xACU,0x04U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x06U,0xACU,0x03U,0x46U,0x02U,0xF6U,0x1FU,0x0CU,0x6CU,0x17U,0x54U,0x17U,0x74U,0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0x88U,0x6AU,0xACU,0x00U,0x61U,0x15U,0x61U,0x17U,0x54U,0x79U,0x0CU,0x01U,0x20U,0x52U,0xC4U,0x7AU,0x14U,0x00U,0x60U,0xC5U,0xAEU,0x01U,0x00U,0x6BU,0xA4U,0x00U,0x61U,0x15U,0x58U,0x6EU,0xC6U,0x01U,0x0DU}};
constexpr std::array<std::uint8_t,30> kReversePartStateRoutine{{0x5EU,0x02U,0xA3U,0xECU,0x7AU,0x06U,0x00U,0x60U,0xC5U,0xAEU,0x19U,0xDDU,0x0DU,0xD4U,0x17U,0xF4U,0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0xA8U,0x6EU,0xECU,0x01U,0x0DU,0x18U,0xCCU}};
constexpr std::array<std::uint8_t,10> kQueueStatusRead{{0x17U,0x74U,0x78U,0x40U,0x6AU,0x28U,0x00U,0x61U,0x11U,0x32U}};
constexpr std::array<std::uint8_t,8> kQueueData1Read{{0x78U,0x40U,0x6AU,0x20U,0x00U,0x61U,0x11U,0x32U}};
constexpr std::array<std::uint8_t,8> kQueueData2Read{{0x78U,0x40U,0x6AU,0x29U,0x00U,0x61U,0x11U,0x32U}};
constexpr std::array<std::uint8_t,8> kQueueRouteTagRead{{0x78U,0x40U,0x6AU,0x2CU,0x00U,0x61U,0x11U,0x32U}};
constexpr std::array<std::uint8_t,4> kMidiChannelExtraction{{0x0CU,0x86U,0xE6U,0x0FU}};
bool same_bytes(const std::vector<std::uint8_t>& rom,std::size_t offset,const std::uint8_t* expected,std::size_t length){
 return offset<=rom.size()&&length<=rom.size()-offset&&
  std::equal(expected,expected+length,rom.begin()+static_cast<std::vector<std::uint8_t>::difference_type>(offset));
}
bool is_permutation(const std::array<std::uint8_t,32>& values){
 std::array<bool,32> seen{};
 for(const auto value:values){
  if(static_cast<std::size_t>(value)>=seen.size()||seen[value])return false;
  seen[value]=true;
 }
 return std::all_of(seen.begin(),seen.end(),[](bool present){return present;});
}
}
bool Swp00PartStateSlotMap::load(const FirmwareRomSet& firmware,std::string& error){
 if(!firmware.ready()){clear();error="QS300 firmware ROM set is not loaded and verified";return false;}
 return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}
bool Swp00PartStateSlotMap::load_normalized_subcpu(const std::vector<std::uint8_t>& sub_cpu,std::string& error){
 clear();error.clear();
 if(sub_cpu.size()!=kRomBytes)return fail(error,"Normalized QS300 SubCPU ROM must be exactly 512 KiB");
 if(!same_bytes(sub_cpu,0x24A0U,kPartStateSlotRoutine.data(),kPartStateSlotRoutine.size())||
    !same_bytes(sub_cpu,0x10260U,kReversePartStateRoutine.data(),kReversePartStateRoutine.size())||
    !same_bytes(sub_cpu,0x241AU,kQueueStatusRead.data(),kQueueStatusRead.size())||
    !same_bytes(sub_cpu,0x2448U,kQueueData1Read.data(),kQueueData1Read.size())||
    !same_bytes(sub_cpu,0x2482U,kQueueData2Read.data(),kQueueData2Read.size())||
    !same_bytes(sub_cpu,0x249EU,kQueueRouteTagRead.data(),kQueueRouteTagRead.size())||
    !same_bytes(sub_cpu,0x24ACU,kMidiChannelExtraction.data(),kMidiChannelExtraction.size()))
  return fail(error,"QS300 H8 MIDI part-state routing instruction sequence mismatch");
 if(kReverseTableOffset+kTableEntries>sub_cpu.size())return fail(error,"QS300 part-state slot tables are outside SubCPU ROM");
 std::array<std::uint8_t,kTableEntries> table{},reverse{};
 std::copy_n(sub_cpu.data()+kTableOffset,kTableEntries,table.begin());
 std::copy_n(sub_cpu.data()+kReverseTableOffset,kTableEntries,reverse.begin());
 if(!is_permutation(table))return fail(error,"QS300 forward slot table is not a permutation");
 if(!is_permutation(reverse))return fail(error,"QS300 reverse slot table is not a permutation");
 for(std::size_t i=0;i<kTableEntries;++i)
  if(reverse[table[i]]!=i)return fail(error,"QS300 reverse slot table is not the inverse permutation");
 m_table=table;m_reverse_table=reverse;m_ready=true;return true;
}
void Swp00PartStateSlotMap::clear() noexcept{m_ready=false;m_table={};m_reverse_table={};}
bool Swp00PartStateSlotMap::resolve(std::uint8_t midi_status,std::uint8_t routing_tag,Swp00PartStateSlotSelection& selection) const noexcept{
 if(!m_ready)return false;
 const std::uint8_t channel=static_cast<std::uint8_t>(midi_status&0x0FU);
 std::uint8_t normalized=channel;
 if(routing_tag==0x02U||routing_tag==0x04U)normalized=static_cast<std::uint8_t>(normalized+0x10U);
 else if(routing_tag==0x03U)normalized=0x1FU;
 const std::uint8_t slot=m_table[normalized];
 if(static_cast<std::size_t>(slot)>=kTableEntries)return false;
 selection.midi_status=midi_status;selection.channel_nibble=channel;
 selection.normalized_index=normalized;selection.slot_index=slot;
 selection.state_address=state_address(slot);return true;
}
bool Swp00PartStateSlotMap::reverse_normalized_index(std::uint8_t slot_index,std::uint8_t& channel_nibble) const noexcept{
 if(!m_ready||static_cast<std::size_t>(slot_index)>=kTableEntries)return false;
 channel_nibble=m_reverse_table[slot_index];return true;
}
std::uint32_t Swp00PartStateSlotMap::state_address(std::uint8_t slot_index) noexcept{
 return kStateBase+static_cast<std::uint32_t>(slot_index)*kStateStride;
}
} // namespace qs300
