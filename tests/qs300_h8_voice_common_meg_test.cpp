#include "qs300/swp00_h8_voice_common_meg.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
namespace { void require(bool x){if(!x)std::exit(EXIT_FAILURE);} }
int main(){
 std::array<std::uint8_t,qs300::Swp00H8VoiceCommonMegCommandBuilder::kCommonBytes> common{};
 common[0x0F]=17U; common[0x10]=23U; common[0x11]=29U;
 common[0x14]=0x12U;common[0x15]=0x34U;
 common[0x16]=0x23U;common[0x17]=0x45U;
 common[0x18]=0x34U;common[0x19]=0x56U;
 common[0x1A]=0x45U;common[0x1B]=0x67U;
 common[0x1C]=0x56U;common[0x1D]=0x78U;common[0x1F]=91U;
 qs300::Swp00H8VoiceCommonMegCommandBuilder builder;
 std::array<qs300::Swp00VoiceCommonMegCommand,qs300::Swp00H8VoiceCommonMegCommandBuilder::kCommandCount> c{};
 std::string error; require(builder.build(common,c,error));
 require(c[0].common_offset==0x0FU&&c[0].raw_value==17U&&c[0].staging_address==0x60034DU&&c[0].mirror_address==0x6002D2U&&c[0].parameter_id==7U&&c[0].parameter_group==3U);
 require(c[1].common_offset==0x10U&&c[1].raw_value==23U&&c[1].staging_address==0x60034EU&&c[1].mirror_address==0x6002D4U&&c[1].parameter_id==8U&&c[1].parameter_group==3U);
 require(c[2].common_offset==0x11U&&c[2].raw_value==29U&&c[2].staging_address==0x6002CCU&&c[2].parameter_id==4U&&c[2].parameter_group==3U);
 constexpr std::array<std::uint16_t,5> words{{0x1234U,0x2345U,0x3456U,0x4567U,0x5678U}};
 constexpr std::array<std::uint32_t,5> addr{{0x6002A4U,0x6002A6U,0x6002A8U,0x6002AAU,0x6002ACU}};
 for(std::size_t i=0;i<5U;++i){const auto& x=c[3U+i];require(x.source_width_bytes==2U&&x.raw_value==words[i]&&x.staging_address==addr[i]&&x.parameter_id==i&&x.parameter_group==2U&&x.transform==qs300::Swp00VoiceCommonMegTransform::H8RangeClampThenDispatch&&x.range_parameter_index==i);}
 require(c[8].common_offset==0x1FU&&c[8].source_width_bytes==1U&&c[8].raw_value==91U&&c[8].staging_address==0x6002B6U&&c[8].parameter_id==9U&&c[8].parameter_group==2U&&c[8].transform==qs300::Swp00VoiceCommonMegTransform::H8RangeClampThenDispatch&&c[8].range_parameter_index==9U);
 qs300::FactoryNormalVoice voice{};voice.common_raw=common;
 std::array<qs300::Swp00VoiceCommonMegCommand,qs300::Swp00H8VoiceCommonMegCommandBuilder::kCommandCount> from_voice{};
 require(builder.build(voice,from_voice,error)&&from_voice[0].raw_value==c[0].raw_value&&from_voice[8].raw_value==c[8].raw_value);
 return EXIT_SUCCESS;
}
