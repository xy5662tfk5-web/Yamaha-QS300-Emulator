#include "qs300/swp00_part_state_slot_map.hpp"
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
namespace { void copy(std::vector<std::uint8_t>& r,std::size_t o,const std::uint8_t* s,std::size_t n){for(std::size_t i=0;i<n;++i)r[o+i]=s[i];} }
int main(){
 std::vector<std::uint8_t> rom(qs300::Swp00PartStateSlotMap::kRomBytes,0U);
 const std::uint8_t code[]={0x6AU,0x2CU,0x00U,0x61U,0x11U,0x32U,0x6AU,0xACU,0x00U,0x61U,0x1FU,0x03U,0x0CU,0x86U,0xE6U,0x0FU,0xACU,0x02U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x10U,0xACU,0x04U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x06U,0xACU,0x03U,0x46U,0x02U,0xF6U,0x1FU,0x0CU,0x6CU,0x17U,0x54U,0x17U,0x74U,0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0x88U,0x6AU,0xACU,0x00U,0x61U,0x15U,0x61U,0x17U,0x54U,0x79U,0x0CU,0x01U,0x20U,0x52U,0xC4U,0x7AU,0x14U,0x00U,0x60U,0xC5U,0xAEU,0x01U,0x00U,0x6BU,0xA4U,0x00U,0x61U,0x15U,0x58U,0x6EU,0xC6U,0x01U,0x0DU};copy(rom,0x24A0U,code,sizeof(code));
 for(std::size_t i=0;i<32U;++i)rom[0x38C88U+i]=static_cast<std::uint8_t>(i);
 rom[0x38C88U]=1U;for(std::size_t i=1;i<9U;++i)rom[0x38C88U+i]=static_cast<std::uint8_t>(i+1U);
 rom[0x38C88U+9U]=0U;
 qs300::Swp00PartStateSlotMap map;std::string error;qs300::Swp00PartStateSlotSelection s;
 if(map.resolve(0U,0U,s)||!map.load_normalized_subcpu(rom,error)||!map.ready())return EXIT_FAILURE;
 if(map.table().size()!=32U||map.table()[0]!=1U||map.table()[8]!=9U||map.table()[9]!=0U||map.table()[10]!=10U||map.table()[31]!=31U)return EXIT_FAILURE;
 if(!map.resolve(0xF0U,0U,s)||s.normalized_index!=0U||s.slot_index!=1U||s.state_address!=0x60C6CEU)return EXIT_FAILURE;
 if(!map.resolve(9U,0U,s)||s.normalized_index!=9U||s.slot_index!=0U||s.state_address!=0x60C5AEU)return EXIT_FAILURE;
 if(!map.resolve(0U,2U,s)||s.normalized_index!=16U||s.slot_index!=16U||s.state_address!=0x60D7AEU)return EXIT_FAILURE;
 if(!map.resolve(15U,4U,s)||s.normalized_index!=31U||s.slot_index!=31U||s.state_address!=0x60E88EU)return EXIT_FAILURE;
 if(!map.resolve(6U,3U,s)||s.normalized_index!=31U||s.slot_index!=31U)return EXIT_FAILURE;
 if(!map.resolve(7U,0x7FU,s)||s.normalized_index!=7U||s.slot_index!=8U)return EXIT_FAILURE;
 auto bad=rom;bad[0x38C88U+31U]=30U;qs300::Swp00PartStateSlotMap badMap;
 if(badMap.load_normalized_subcpu(bad,error)||badMap.ready())return EXIT_FAILURE;
 auto badCode=rom;badCode[0x24ACU]^=1U;qs300::Swp00PartStateSlotMap badCodeMap;
 if(badCodeMap.load_normalized_subcpu(badCode,error)||badCodeMap.ready())return EXIT_FAILURE;
 return EXIT_SUCCESS;
}
