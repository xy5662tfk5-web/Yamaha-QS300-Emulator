#include "qs300/swp00_h8_meg_selector_resolver.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstdio>
#include <string>
#include <vector>

namespace {
void require_at(bool value, int line) {
    if (!value) {
        std::fprintf(stderr, "QS300 MEG selector resolver test failed at line %d\\n", line);
        std::exit(EXIT_FAILURE);
    }
}
}
#define REQUIRE(x) require_at((x), __LINE__)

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
 std::string error; REQUIRE(resolver.load_normalized_subcpu(rom,error));
 qs300::Swp00H8MegSelectorInputs input{};
 qs300::Swp00MegRuntimeSelectors out{};
 input.family_a_type=2U;input.family_a_index=3U;
 input.family_b_type=0x42U;input.family_b_index=8U;
 input.family_c_type=0x41U;input.family_c_index=8U;
 input.meg_control_600042=3U;
 REQUIRE(resolver.resolve(input,out,error));
 REQUIRE(out.family_a==7U&&out.family_b==13U&&out.family_c==20U&&
         out.family_c_mode==2U&&out.meg_control_600042==3U);
 input.family_a_type=5U;input.family_a_index=0U;
 REQUIRE(resolver.resolve(input,out,error)&&out.family_a==0U);
 input.family_a_type=0x12U;
 REQUIRE(resolver.resolve(input,out,error)&&out.family_a==0U);
 input.family_a_type=0x13U;input.family_a_index=10U;
 REQUIRE(resolver.resolve(input,out,error)&&out.family_a==12U);
 input.family_b_type=0x44U;
 REQUIRE(resolver.resolve(input,out,error)&&out.family_b==0U);
 input.family_c_type=0x14U;input.family_c_index=2U;
 REQUIRE(resolver.resolve(input,out,error)&&out.family_c==12U&&out.family_c_mode==3U);
 input.family_c_type=0x4FU;
 REQUIRE(resolver.resolve(input,out,error)&&out.family_c==1U&&out.family_c_mode==0U);
 input.family_c_type=0x0BU;input.mode_flags_6002d6=3U; // H8 tests bit 0, not exact equality.
 REQUIRE(resolver.resolve(input,out,error)&&out.family_c==0U&&out.family_c_mode==0U);
 input.mode_flags_6002d6=2U;
 REQUIRE(resolver.resolve(input,out,error)&&out.family_c==1U&&out.family_c_mode==0U);
 input.family_c_type=0x20U;input.current_family_c_selector=8U;input.current_family_c_mode=1U;
 REQUIRE(resolver.resolve(input,out,error)&&out.family_c==8U&&out.family_c_mode==1U);

 // Reproduce H8's actual power-on data movement from the ROM initializer blocks.
 rom[0x7028EU]=1U; rom[0x7028FU]=0U;       // A type 1/index 0.
 rom[0x702E0U]=0x41U; rom[0x702E1U]=8U;   // B mode 0: type 41/index 8.
 rom[0x702A2U]=0x41U; rom[0x702A3U]=0U;  // B other mode: type 41/index 0.
 rom[0x702B8U]=5U; rom[0x702B9U]=0U;     // C type 5/index 0.
 rom[0x702B8U+0x1AU]=0U;                // 611C42 -> 6002D6 bit 0 clear.
 rom[0x6FF6EU+10U]=4U;                  // A default selector.
 rom[0x6FFD2U+8U]=5U;                    // B mode 0 selector.
 rom[0x6FFD2U+0U]=9U;                    // B other-mode selector.

 // The resolver owns a ROM copy; reload after modifying the fixture tables.
 require(resolver.load_normalized_subcpu(rom,error));

 qs300::Swp00MegRuntimeSelectors power_on{};
 REQUIRE(resolver.resolve_power_on_defaults(0U,power_on,error));
 if (!(power_on.family_a==4U&&power_on.family_b==5U&&
       power_on.family_c==1U&&power_on.family_c_mode==0U&&
       power_on.meg_control_600042==0U)) {
     std::fprintf(stderr, "power-on mode0 A=%u B=%u C=%u Cmode=%u control=%u\\n",
         static_cast<unsigned>(power_on.family_a),
         static_cast<unsigned>(power_on.family_b),
         static_cast<unsigned>(power_on.family_c),
         static_cast<unsigned>(power_on.family_c_mode),
         static_cast<unsigned>(power_on.meg_control_600042));
     std::exit(EXIT_FAILURE);
 }
 REQUIRE(resolver.resolve_power_on_defaults(1U,power_on,error));
 REQUIRE(power_on.family_a==4U&&power_on.family_b==9U&&
         power_on.family_c==1U&&power_on.family_c_mode==0U&&
         power_on.meg_control_600042==0U);

 auto bad=rom;bad[0x70090U+10U+8U]=23U;
 qs300::Swp00H8MegSelectorResolver rejected;
 REQUIRE(!rejected.load_normalized_subcpu(bad,error));
 REQUIRE(!rejected.ready()&&!error.empty());
 return EXIT_SUCCESS;
}
