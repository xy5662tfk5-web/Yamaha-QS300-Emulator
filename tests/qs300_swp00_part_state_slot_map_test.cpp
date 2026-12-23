#include "qs300/swp00_part_state_slot_map.hpp"
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
namespace {void copy(std::vector<std::uint8_t>& r,std::size_t o,const std::uint8_t* s,std::size_t n){for(std::size_t i=0;i<n;++i)r[o+i]=s[i];}}
int main(){
 std::vector<std::uint8_t> rom(qs300::Swp00PartStateSlotMap::kRomBytes,0U);
 const std::uint8_t forward_code[]={0x6AU,0x2CU,0x00U,0x61U,0x11U,0x32U,0x6AU,0xACU,0x00U,0x61U,0x1FU,0x03U,0x0CU,0x86U,0xE6U,0x0FU,0xACU,0x02U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x10U,0xACU,0x04U,0x46U,0x06U,0x86U,0x10U,0x58U,0x00U,0x00U,0x06U,0xACU,0x03U,0x46U,0x02U,0xF6U,0x1FU,0x0CU,0x6CU,0x17U,0x54U,0x17U,0x74U,0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0x88U,0x6AU,0xACU,0x00U,0x61U,0x15U,0x61U,0x17U,0x54U,0x79U,0x0CU,0x01U,0x20U,0x52U,0xC4U,0x7AU,0x14U,0x00U,0x60U,0xC5U,0xAEU,0x01U,0x00U,0x6BU,0xA4U,0x00U,0x61U,0x15U,0x58U,0x6EU,0xC6U,0x01U,0x0DU};
 const std::uint8_t reverse_code[]={0x5EU,0x02U,0xA3U,0xECU,0x7AU,0x06U,0x00U,0x60U,0xC5U,0xAEU,0x19U,0xDDU,0x0DU,0xD4U,0x17U,0xF4U,0x78U,0x40U,0x6AU,0x2CU,0x00U,0x03U,0x8CU,0xA8U,0x6EU,0xECU,0x01U,0x0DU,0x18U,0xCCU};
 const std::uint8_t queue_status[]={0x17,0x74,0x78,0x40,0x6A,0x28,0x00,0x61,0x11,0x32};
 const std::uint8_t queue_data1[]={0x78,0x40,0x6A,0x20,0x00,0x61,0x11,0x32};
 const std::uint8_t queue_data2[]={0x78,0x40,0x6A,0x29,0x00,0x61,0x11,0x32};
 const std::uint8_t queue_tag[]={0x78,0x40,0x6A,0x2C,0x00,0x61,0x11,0x32};
 const std::uint8_t extract[]={0x0C,0x86,0xE6,0x0F};
 copy(rom,0x24A0U,forward_code,sizeof(forward_code));copy(rom,0x10260U,reverse_code,sizeof(reverse_code));
 copy(rom,0x241AU,queue_status,sizeof(queue_status));copy(rom,0x2448U,queue_data1,sizeof(queue_data1));
 copy(rom,0x2482U,queue_data2,sizeof(queue_data2));copy(rom,0x249EU,queue_tag,sizeof(queue_tag));copy(rom,0x24ACU,extract,sizeof(extract));
 for(std::size_t i=0;i<32U;++i)rom[0x38C88U+i]=static_cast<std::uint8_t>(i);
 rom[0x38C88U]=1U;for(std::size_t i=1;i<9U;++i)rom[0x38C88U+i]=static_cast<std::uint8_t>(i+1U);rom[0x38C88U+9U]=0U;
 for(std::size_t i=0;i<32U;++i)rom[0x38CA8U+rom[0x38C88U+i]]=static_cast<std::uint8_t>(i);
 qs300::Swp00PartStateSlotMap map;std::string error;qs300::Swp00PartStateSlotSelection s;
 if(map.resolve(0x90U,0U,s)||!map.load_normalized_subcpu(rom,error)||!map.ready())return EXIT_FAILURE;
 if(map.table()[0]!=1U||map.table()[8]!=9U||map.table()[9]!=0U||map.table()[10]!=10U||map.table()[31]!=31U)return EXIT_FAILURE;
 if(map.reverse_table()[0]!=9U||map.reverse_table()[1]!=0U||map.reverse_table()[9]!=8U)return EXIT_FAILURE;
 if(!map.resolve(0x90U,0U,s)||s.channel_nibble!=0U||s.normalized_index!=0U||s.slot_index!=1U||s.state_address!=0x60C6CEU)return EXIT_FAILURE;
 if(!map.resolve(0x99U,0U,s)||s.channel_nibble!=9U||s.slot_index!=0U||s.state_address!=0x60C5AEU)return EXIT_FAILURE;
 if(!map.resolve(0x90U,2U,s)||s.normalized_index!=16U||s.slot_index!=16U||s.state_address!=0x60D7AEU)return EXIT_FAILURE;
 if(!map.resolve(0x9FU,4U,s)||s.normalized_index!=31U||s.slot_index!=31U||s.state_address!=0x60E88EU)return EXIT_FAILURE;
 if(!map.resolve(0x95U,3U,s)||s.normalized_index!=31U||s.slot_index!=31U)return EXIT_FAILURE;
 if(!map.resolve(0x97U,0x7FU,s)||s.normalized_index!=7U||s.slot_index!=8U)return EXIT_FAILURE;
 std::uint8_t channel=0xFFU;
 if(!map.reverse_normalized_index(1U,channel)||channel!=0U)return EXIT_FAILURE;
 if(!map.reverse_normalized_index(0U,channel)||channel!=9U)return EXIT_FAILURE;
 if(!map.reverse_normalized_index(16U,channel)||channel!=16U)return EXIT_FAILURE;
 if(map.reverse_normalized_index(32U,channel))return EXIT_FAILURE;
 auto bad=rom;bad[0x38C88U+31U]=30U;qs300::Swp00PartStateSlotMap badMap;
 if(badMap.load_normalized_subcpu(bad,error)||badMap.ready())return EXIT_FAILURE;
 auto badCode=rom;badCode[0x24ACU]^=1U;qs300::Swp00PartStateSlotMap badCodeMap;
 if(badCodeMap.load_normalized_subcpu(badCode,error)||badCodeMap.ready())return EXIT_FAILURE;
 return EXIT_SUCCESS;
}
