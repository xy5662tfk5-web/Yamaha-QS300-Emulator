#include "qs300/swp00_h8_meg_selector_resolver.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace { void require(bool v){if(!v)std::exit(EXIT_FAILURE);} }

int main(){
 std::vector<std::uint8_t> rom(0x80000U,0U);
 rom[0x6FF6EU+2U*10U+3U]=7U;
 rom[0x6FFA0U+3U*10U]=12U;
 rom[0x6FFD2U+10U+8U]=13U;
 rom[0x70090U+10U+8U]=20U;
 rom[0x701D0U+10U+8U]=2U;
 rom[0x70086U+2U]=12U;
 rom[0x701C6U+2U]=3U;
 qs300::Swp00H8MegSelectorResolver resolver;
 std::string error; require(resolver.load_normalized_subcpu(rom,error));
 qs300::Swp00H8MegSelectorInputs input{};
 qs300::Swp00MegRuntimeSelectors out{};
 input.family_a_type=2U;input.family_a_index=3U;
 input.family_b_type=0x42U;input.family_b_index=8U;
 input.family_c_type=0x41U;input.family_c_index=8U;
 input.meg_control_600042=3U;
 require(resolver.resolve(input,out,error));
 require(out.family_a==7U&&out.family_b==13U&&out.family_c==20U&&
         out.family_c_mode==2U&&out.meg_control_600042==3U);
 input.family_a_type=5U;input.family_a_index=0U;
 require(resolver.resolve(input,out,error)&&out.family_a==0U);
 input.family_a_type=0x12U;
 require(resolver.resolve(input,out,error)&&out.family_a==0U);
 input.family_a_type=0x13U;input.family_a_index=10U;
 require(resolver.resolve(input,out,error)&&out.family_a==12U);
 input.family_b_type=0x44U;
 require(resolver.resolve(input,out,error)&&out.family_b==0U);
 input.family_c_type=0x14U;input.family_c_index=2U;
 require(resolver.resolve(input,out,error)&&out.family_c==12U&&out.family_c_mode==3U);
 input.family_c_type=0x4FU;
 require(resolver.resolve(input,out,error)&&out.family_c==1U&&out.family_c_mode==0U);
 input.family_c_type=0x0BU;input.mode_flags_6002d6=3U; // H8 tests bit 0, not exact equality.
 require(resolver.resolve(input,out,error)&&out.family_c==0U&&out.family_c_mode==0U);
 input.mode_flags_6002d6=2U;
 require(resolver.resolve(input,out,error)&&out.family_c==1U&&out.family_c_mode==0U);
 input.family_c_type=0x20U;input.current_family_c_selector=8U;input.current_family_c_mode=1U;
 require(resolver.resolve(input,out,error)&&out.family_c==8U&&out.family_c_mode==1U);
 auto bad=rom;bad[0x70090U+10U+8U]=23U;
 qs300::Swp00H8MegSelectorResolver rejected;
 require(rejected.load_normalized_subcpu(bad,error));
 input.family_c_type=0x41U;input.family_c_index=8U;
 require(!rejected.resolve(input,out,error)&&!error.empty());
 return EXIT_SUCCESS;
}
