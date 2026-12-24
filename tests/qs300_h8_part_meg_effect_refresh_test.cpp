#include "qs300/swp00_h8_part_meg_effect_refresh.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require_at(bool ok,int line) {
    if(!ok) {
        std::fprintf(stderr,"QS300 Part-MEG refresh test failed at line %d\\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define require(ok) require_at((ok),__LINE__)
void put_be16(std::vector<std::uint8_t>& rom,std::size_t address,std::uint16_t value) {
    rom[address]=static_cast<std::uint8_t>(value>>8U);
    rom[address+1U]=static_cast<std::uint8_t>(value);
}
}

int main() {
    std::vector<std::uint8_t> rom(0x80000U,0U);
    for(std::size_t i=0;i<128U;++i) {
        rom[0x2E582U+i]=static_cast<std::uint8_t>(255U-(i*255U)/127U);
        rom[0x705EEU+i]=static_cast<std::uint8_t>(255U-(i*255U)/127U);
        put_be16(rom,0x7046EU+i*2U,static_cast<std::uint16_t>(512U-(i*512U)/127U));
    }
    for(std::size_t i=0;i<128U;++i)
        rom[0x7056EU+i]=static_cast<std::uint8_t>(128U-i);
    // The audited H8 parameter curve reserves the first two and final
    // entries as 0xFF sentinel values; index 8 remains the expected value 120.
    rom[0x7056EU+0U]=0xFFU;
    rom[0x7056EU+1U]=0xFFU;
    rom[0x7056EU+128U]=0xFFU;

    qs300::Swp00H8PartMegEffectRefresh refresh;
    std::string error;
    require(refresh.load_normalized_subcpu(rom,error));

    qs300::Swp00H8PartMegEffectInputs input{};
    input.reverb_scale_60034D=127U;
    input.chorus_scale_60034E=127U;
    input.parameter_60034F=120U;
    input.selector_60034B=127U;
    input.selector_60034C=127U;
    input.global_selector_60FDBA=127U;
    input.chorus_state_600373=0U;
    qs300::Swp00H8PartMegEffectShadow shadow{};
    require(refresh.refresh_all(input,shadow,error));
    require(shadow.updated);
    require(shadow.base_600032==120U);
    require(shadow.base_600034==8U);
    require(shadow.coefficient_600006==static_cast<std::uint16_t>(512U-(120U*512U)/127U));
    require(shadow.coefficient_600008==static_cast<std::uint16_t>(512U-(8U*512U)/127U));
    // Reverb scale 127 indexes 0x00, then +8. First base crosses 127
    // and saturates the ROM coefficient lookup at index 127.
    require(shadow.reverb_60000A==0U);
    require(shadow.reverb_60000C==static_cast<std::uint16_t>(512U-(16U*512U)/127U));
    // Chorus state byte zero adds +0x10 before the 0x7046E lookup.
    require(shadow.chorus_60000E==0U);
    require(shadow.chorus_600010==static_cast<std::uint16_t>(512U-(24U*512U)/127U));
    require(shadow.reverb_mirror_600026==shadow.reverb_60000A);
    require(shadow.reverb_mirror_600028==shadow.reverb_60000C);
    require(shadow.chorus_mirror_60002A==shadow.chorus_60000E);
    require(shadow.chorus_mirror_60002C==shadow.chorus_600010);

    // H8 0x17B28 and 0x17B96 operate on already established base words and
    // preserve unrelated coefficient shadows.
    qs300::Swp00H8PartMegEffectShadow partial=shadow;
    input.reverb_scale_60034D=64U;
    require(refresh.refresh_reverb(input,partial,error));
    require(partial.reverb_scale_60034D==64U && partial.chorus_60000E==shadow.chorus_60000E);
    input.chorus_scale_60034E=64U;
    input.chorus_state_600373=1U;
    require(refresh.refresh_chorus(input,partial,error));
    require(partial.chorus_scale_60034E==64U && partial.reverb_60000A==shadow.reverb_60000A);

    // 0x600344 protects the DSP from mid-write updates.
    input.update_busy_600344=1U;
    qs300::Swp00H8PartMegEffectShadow locked{};
    require(refresh.refresh_all(input,locked,error));
    require(!locked.updated);

    auto bad=rom;
    bad[0x2E582U+1U]=0xFFU;
    qs300::Swp00H8PartMegEffectRefresh rejected;
    require(!rejected.load_normalized_subcpu(bad,error) && !rejected.ready());
    return EXIT_SUCCESS;
}
