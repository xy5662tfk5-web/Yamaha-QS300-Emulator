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

    // The six H8 RAM words are copied to distinct MEG constant-window
    // byte addresses by the single-word transfer helper at 0x27702.
    qs300::Swp00MegRegisterFile meg_registers;
    qs300::Swp00H8PartMegEffectRegisterWriteResult write_result{};
    require(refresh.write_all_registers(shadow,meg_registers,write_result,error));
    require(write_result.words_written==6U && !write_result.skipped_not_updated);
    std::uint16_t meg_word=0U;
    require(meg_registers.read_constant_word(24U,meg_word) &&
            meg_word==shadow.coefficient_600006); // 0x230
    require(meg_registers.read_constant_word(15U,meg_word) &&
            meg_word==shadow.coefficient_600008); // 0x21E
    require(meg_registers.read_constant_word(20U,meg_word) &&
            meg_word==shadow.reverb_60000A); // 0x228
    require(meg_registers.read_constant_word(21U,meg_word) &&
            meg_word==shadow.reverb_60000C); // 0x22A
    require(meg_registers.read_constant_word(3U,meg_word) &&
            meg_word==shadow.chorus_60000E); // 0x206
    require(meg_registers.read_constant_word(6U,meg_word) &&
            meg_word==shadow.chorus_600010); // 0x20C

    // Partial refreshes commit only the two corresponding wet coefficients.
    meg_registers.reset();
    {
        qs300::Swp00H8PartMegEffectShadow reverb_only=shadow;
        input.reverb_scale_60034D=64U;
        require(refresh.refresh_reverb(input,reverb_only,error));
        require(refresh.write_reverb_registers(reverb_only,meg_registers,write_result,error));
        require(write_result.words_written==2U);
        require(meg_registers.read_constant_word(20U,meg_word) &&
                meg_word==reverb_only.reverb_60000A);
        require(meg_registers.read_constant_word(21U,meg_word) &&
                meg_word==reverb_only.reverb_60000C);
        require(meg_registers.read_constant_word(24U,meg_word) && meg_word==0U);

        meg_registers.reset();
        qs300::Swp00H8PartMegEffectShadow chorus_only=shadow;
        input.chorus_scale_60034E=64U;
        input.chorus_state_600373=1U;
        require(refresh.refresh_chorus(input,chorus_only,error));
        require(refresh.write_chorus_registers(chorus_only,meg_registers,write_result,error));
        require(write_result.words_written==2U);
        require(meg_registers.read_constant_word(3U,meg_word) &&
                meg_word==chorus_only.chorus_60000E);
        require(meg_registers.read_constant_word(6U,meg_word) &&
                meg_word==chorus_only.chorus_600010);
        require(meg_registers.read_constant_word(20U,meg_word) && meg_word==0U);
    }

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

    // The full 0x17CC6 entry is reached from setter routines with different
    // busy gates. Restore the original test scales, then verify the full
    // routine computes all six words even when entered with busy==1.
    input.reverb_scale_60034D=127U;
    input.chorus_scale_60034E=127U;
    input.chorus_state_600373=0U;
    qs300::Swp00H8PartMegEffectInputs full_refresh_busy=input;
    // Unlike the partial 0x17B28/0x17B96 helpers, H8 0x17CC6 has no
    // internal busy guard. The setter caller decides whether to enter it.
    full_refresh_busy.update_busy_600344=1U;
    qs300::Swp00H8PartMegEffectShadow full_busy{};
    require(refresh.refresh_all(full_refresh_busy,full_busy,error));
    require(full_busy.updated);
    require(full_busy.coefficient_600006==shadow.coefficient_600006);
    require(full_busy.coefficient_600008==shadow.coefficient_600008);
    require(full_busy.reverb_60000A==shadow.reverb_60000A);
    require(full_busy.reverb_60000C==shadow.reverb_60000C);
    require(full_busy.chorus_60000E==shadow.chorus_60000E);
    require(full_busy.chorus_600010==shadow.chorus_600010);
    require(refresh.write_all_registers(full_busy,meg_registers,write_result,error));
    require(write_result.words_written==6U && !write_result.skipped_not_updated);

    // Partial Reverb/Chorus helpers contain their own 0x600344!=0 early exit.
    qs300::Swp00H8PartMegEffectShadow locked{};
    require(refresh.refresh_reverb(full_refresh_busy,locked,error));
    require(!locked.updated);
    require(refresh.write_reverb_registers(locked,meg_registers,write_result,error));
    require(write_result.skipped_not_updated && write_result.words_written==0U);
    require(refresh.refresh_chorus(full_refresh_busy,locked,error));
    require(!locked.updated);

    auto bad=rom;
    bad[0x2E582U+2U]=0xFFU;
    qs300::Swp00H8PartMegEffectRefresh rejected;
    require(!rejected.load_normalized_subcpu(bad,error) && !rejected.ready());
    return EXIT_SUCCESS;
}
