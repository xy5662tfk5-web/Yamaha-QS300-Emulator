#include "qs300/swp00_part_state_slot_map.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
namespace qs300 { namespace {
bool fail(std::string& error,const std::string& message){error=message;return false;}
constexpr std::array<std::uint8_t,88> kPartStateSlotRoutine{{0x6AU,0x2CU,0x00U,0x61U,0x11U,0x32U,0x6AU,0xACU,0x00U,0x61U,0x1FU,0x03U,0x0CU,0x86U,0xE6U,0x0FU,0xACU,0x02U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x10U,0xACU,0x04U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x06U,0xACU,0x03U,0x46U,0x02U,0xF6U,0x1FU,0x0CU,0x6CU,0x17U,0x54U,0x17U,0x74U,0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0x88U,0x6AU,0xACU,0x00U,0x61U,0x15U,0x61U,0x17U,0x54U,0x79U,0x0CU,0x01U,0x20U,0x52U,0xC4U,0x7AU,0x14U,0x00U,0x60U,0xC5U,0xAEU,0x01U,0x00U,0x6BU,0xA4U,0x00U,0x61U,0x15U,0x58U,0x6EU,0xC6U,0x01U,0x0DU}};
bool same_bytes(const std::vector<std::uint8_t>& rom,std::size_t offset,const std::uint8_t* expected,std::size_t length){
 return offset<=rom.size()&&length<=rom.size()-offset&&
  std::equal(expected,expected+length,rom.begin()+static_cast<std::vector<std::uint8_t>::difference_type>(offset));
}
}
bool Swp00PartStateSlotMap::load(const FirmwareRomSet& firmware,std::string& error){
 if(!firmware.ready()){clear();error="QS300 firmware ROM set is not loaded and verified";return false;}
 return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}
bool Swp00PartStateSlotMap::load_normalized_subcpu(const std::vector<std::uint8_t>& sub_cpu,std::string& error){
 clear();error.clear();
 if(sub_cpu.size()!=kRomBytes)return fail(error,"Normalized QS300 SubCPU ROM must be exactly 512 KiB");
 if(!same_bytes(sub_cpu,0x24A0U,kPartStateSlotRoutine.data(),kPartStateSlotRoutine.size()))
  return fail(error,"QS300 H8 part-state slot selection routine mismatch");
 if(kTableOffset+kTableEntries>sub_cpu.size())return fail(error,"QS300 part-state slot table is outside SubCPU ROM");
 std::array<std::uint8_t,kTableEntries> table{};std::array<bool,kTableEntries> seen{};
 std::copy_n(sub_cpu.data()+kTableOffset,kTableEntries,table.begin());
 for(const auto value:table){
  if(static_cast<std::size_t>(value)>=kTableEntries)return fail(error,"QS300 part-state slot table contains an out-of-range slot");
  if(seen[value])return fail(error,"QS300 part-state slot table is not a permutation");
  seen[value]=true;
 }
 if(!std::all_of(seen.begin(),seen.end(),[](bool present){return present;}))return fail(error,"QS300 part-state slot table is missing a slot");
 m_table=table;m_ready=true;return true;
}
void Swp00PartStateSlotMap::clear() noexcept {m_ready=false;m_table={};}
bool Swp00PartStateSlotMap::resolve(std::uint8_t requested_index,std::uint8_t routing_code,Swp00PartStateSlotSelection& selection) const noexcept{
 if(!m_ready)return false;
 std::uint8_t normalized=static_cast<std::uint8_t>(requested_index&0x0FU);
 if(routing_code==0x02U||routing_code==0x04U)normalized=static_cast<std::uint8_t>(normalized+0x10U);
 else if(routing_code==0x03U)normalized=0x1FU;
 const std::uint8_t slot=m_table[normalized];
 if(static_cast<std::size_t>(slot)>=kTableEntries)return false;
 selection.requested_index=requested_index;selection.normalized_index=normalized;
 selection.slot_index=slot;selection.state_address=state_address(slot);return true;
}
std::uint32_t Swp00PartStateSlotMap::state_address(std::uint8_t slot_index) noexcept{
 return kStateBase+static_cast<std::uint32_t>(slot_index)*kStateStride;
}
} // namespace qs300
