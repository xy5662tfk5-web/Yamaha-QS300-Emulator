#include "qs300/swp00_h8_part_meg_effect_refresh.hpp"
#include "qs300/swp00_meg_register_file.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {
namespace {
bool range_ok(std::size_t size,std::size_t address,std::size_t count) noexcept {
    return address<=size && count<=size-address;
}
std::uint16_t read_be16(const std::vector<std::uint8_t>& rom,std::size_t address) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(rom[address])<<8U) |
         static_cast<std::uint16_t>(rom[address+1U]));
}
bool nonincreasing(const std::array<std::uint8_t,128>& values) noexcept {
    for(std::size_t i=1;i<values.size();++i)
        if(values[i]>values[i-1U]) return false;
    return true;
}
bool nonincreasing_words(const std::array<std::uint16_t,128>& values) noexcept {
    for(std::size_t i=1;i<values.size();++i)
        if(values[i]>values[i-1U]) return false;
    return true;
}

template <std::size_t N>
bool write_meg_words(
    const std::array<std::array<std::uint16_t,2>,N>& words,
    Swp00MegRegisterFile& registers,
    Swp00H8PartMegEffectRegisterWriteResult& result,
    std::string& error) noexcept {
    // Validate the entire batch before touching the register image.
    for(const auto& word:words) {
        const auto address=word[0];
        if((address&1U)!=0U ||
           address<Swp00MegRegisterFile::kConstantBase ||
           static_cast<std::uint32_t>(address)+1U>
               Swp00MegRegisterFile::kConstantEnd) {
            error="QS300 H8 Part-MEG transfer maps outside the aligned MEG constant window";
            return false;
        }
    }
    for(const auto& word:words) {
        const auto address=word[0];
        const auto value=word[1];
        const auto high=static_cast<std::uint8_t>(value>>8U);
        const auto low=static_cast<std::uint8_t>(value&0x00FFU);
        if(!registers.write_byte(address,high) ||
           !registers.write_byte(static_cast<std::uint16_t>(address+1U),low)) {
            result={};
            error="QS300 H8 Part-MEG transfer could not write the SWP00 constant register";
            return false;
        }
        ++result.words_written;
    }
    return true;
}
} // namespace

bool Swp00H8PartMegEffectRefresh::load(const FirmwareRomSet& firmware,std::string& error) {
    if(!firmware.ready()) {
        clear();
        error="QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}

bool Swp00H8PartMegEffectRefresh::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,std::string& error) {
    clear();
    error.clear();
    if(rom.size()!=kRomBytes) {
        error="Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    if(!range_ok(rom.size(),kWetCurveAddress,kWetCurveBytes) ||
       !range_ok(rom.size(),kCoefficientCurveAddress,kCoefficientCurveWords*2U) ||
       !range_ok(rom.size(),kSelectorCurveAddress,kSelectorCurveBytes) ||
       !range_ok(rom.size(),kParameterCurveAddress,kParameterCurveBytes)) {
        error="QS300 H8 Part-MEG effect lookup table is outside SubCPU ROM";
        return false;
    }
    std::array<std::uint8_t,kWetCurveBytes> wet{};
    std::array<std::uint16_t,kCoefficientCurveWords> coeff{};
    std::array<std::uint8_t,kSelectorCurveBytes> selector{};
    std::array<std::uint8_t,kParameterCurveBytes> parameter{};
    for(std::size_t i=0;i<wet.size();++i) {
        wet[i]=rom[kWetCurveAddress+i];
        selector[i]=rom[kSelectorCurveAddress+i];
        coeff[i]=read_be16(rom,kCoefficientCurveAddress+i*2U);
    }
    for(std::size_t i=0;i<parameter.size();++i)
        parameter[i]=rom[kParameterCurveAddress+i];
    if(wet.front()!=0xFFU || wet.back()!=0U || !nonincreasing(wet) ||
       selector.front()!=0xFFU || selector.back()!=0U || !nonincreasing(selector) ||
       coeff.front()!=0x0200U || coeff.back()!=0U || !nonincreasing_words(coeff) ||
       parameter.front()!=0xFFU || parameter[1U]!=0xFFU || parameter.back()!=0xFFU) {
        error="QS300 H8 Part-MEG effect lookup tables failed ROM endpoint/order validation";
        return false;
    }
    m_wet_curve=wet;
    m_coefficient_curve=coeff;
    m_selector_curve=selector;
    m_parameter_curve=parameter;
    m_ready=true;
    return true;
}

void Swp00H8PartMegEffectRefresh::clear() noexcept {
    m_ready=false;
    m_wet_curve.fill(0U);
    m_coefficient_curve.fill(0U);
    m_selector_curve.fill(0U);
    m_parameter_curve.fill(0U);
}

std::uint16_t Swp00H8PartMegEffectRefresh::coefficient(std::uint16_t index) const noexcept {
    // H8 0x17C98 clamps an unsigned word to 0x7F before indexing 0x7046E.
    return m_coefficient_curve[std::min<std::size_t>(index,127U)];
}

std::uint16_t Swp00H8PartMegEffectRefresh::add_word(
    std::uint16_t left,std::uint16_t right) noexcept {
    return static_cast<std::uint16_t>(static_cast<std::uint32_t>(left)+right);
}

bool Swp00H8PartMegEffectRefresh::refresh_reverb(
    const Swp00H8PartMegEffectInputs& input,Swp00H8PartMegEffectShadow& value,
    std::string& error) const noexcept {
    error.clear();
    if(!m_ready) { error="QS300 H8 Part-MEG refresh tables are not loaded"; return false; }
    if(input.update_busy_600344!=0U) { value.updated=false; return true; }
    if(input.reverb_scale_60034D>=128U) { error="QS300 Reverb scale exceeds 127"; return false; }
    value.reverb_scale_60034D=input.reverb_scale_60034D;
    const auto attenuation=add_word(m_wet_curve[input.reverb_scale_60034D],8U);
    value.reverb_60000A=coefficient(add_word(value.base_600032,attenuation));
    value.reverb_60000C=coefficient(add_word(value.base_600034,attenuation));
    value.reverb_mirror_600026=value.reverb_60000A;
    value.reverb_mirror_600028=value.reverb_60000C;
    value.updated=true;
    return true;
}

bool Swp00H8PartMegEffectRefresh::refresh_chorus(
    const Swp00H8PartMegEffectInputs& input,Swp00H8PartMegEffectShadow& value,
    std::string& error) const noexcept {
    error.clear();
    if(!m_ready) { error="QS300 H8 Part-MEG refresh tables are not loaded"; return false; }
    if(input.update_busy_600344!=0U) { value.updated=false; return true; }
    if(input.chorus_scale_60034E>=128U) { error="QS300 Chorus scale exceeds 127"; return false; }
    value.chorus_scale_60034E=input.chorus_scale_60034E;
    auto attenuation=static_cast<std::uint16_t>(m_wet_curve[input.chorus_scale_60034E]);
    if(input.chorus_state_600373==0U) attenuation=add_word(attenuation,0x10U);
    value.chorus_60000E=coefficient(add_word(value.base_600032,attenuation));
    value.chorus_600010=coefficient(add_word(value.base_600034,attenuation));
    value.chorus_mirror_60002A=value.chorus_60000E;
    value.chorus_mirror_60002C=value.chorus_600010;
    value.updated=true;
    return true;
}

bool Swp00H8PartMegEffectRefresh::refresh_all(
    const Swp00H8PartMegEffectInputs& input,Swp00H8PartMegEffectShadow& output,
    std::string& error) const noexcept {
    output={};
    error.clear();
    if(!m_ready) { error="QS300 H8 Part-MEG refresh tables are not loaded"; return false; }
    // H8 0x17CC6 contains no 0x600344 test. The caller-side setters
    // (0x17C24/0x17C4C/0x17C72/0x1887E) own the complementary busy gates.
    if(input.reverb_scale_60034D>=128U || input.chorus_scale_60034E>=128U ||
       input.selector_60034B>=128U || input.selector_60034C>=128U ||
       input.global_selector_60FDBA>=128U || input.parameter_60034F>128U) {
        error="QS300 H8 Part-MEG selector/value is outside its ROM lookup range";
        return false;
    }

    // H8 0x17CC6: sum three 0x705EE selector bytes into the parameter bias.
    auto bias=static_cast<std::uint16_t>(m_selector_curve[input.selector_60034B]);
    bias=add_word(bias,m_selector_curve[input.selector_60034C]);
    bias=add_word(bias,m_selector_curve[input.global_selector_60FDBA]);

    // H8 0x17CC6 uses 0x80 - 60034F for the first base and 60034F for the second.
    const auto inverse=static_cast<std::uint8_t>(0x80U-input.parameter_60034F);
    output.base_600032=add_word(m_parameter_curve[inverse],bias);
    output.base_600034=add_word(m_parameter_curve[input.parameter_60034F],bias);
    output.coefficient_600006=coefficient(output.base_600032);
    output.coefficient_600008=coefficient(output.base_600034);
    output.parameter_60034F=input.parameter_60034F;

    // H8 0x17CC6 calculates both wet blocks directly; unlike the partial
    // 0x17B28/0x17B96 entry points, it does not inspect 0x600344.
    output.reverb_scale_60034D=input.reverb_scale_60034D;
    const auto reverb_attenuation=add_word(
        m_wet_curve[input.reverb_scale_60034D],8U);
    output.reverb_60000A=coefficient(
        add_word(output.base_600032,reverb_attenuation));
    output.reverb_60000C=coefficient(
        add_word(output.base_600034,reverb_attenuation));
    output.reverb_mirror_600026=output.reverb_60000A;
    output.reverb_mirror_600028=output.reverb_60000C;

    output.chorus_scale_60034E=input.chorus_scale_60034E;
    auto chorus_attenuation=static_cast<std::uint16_t>(
        m_wet_curve[input.chorus_scale_60034E]);
    if(input.chorus_state_600373==0U)
        chorus_attenuation=add_word(chorus_attenuation,0x10U);
    output.chorus_60000E=coefficient(
        add_word(output.base_600032,chorus_attenuation));
    output.chorus_600010=coefficient(
        add_word(output.base_600034,chorus_attenuation));
    output.chorus_mirror_60002A=output.chorus_60000E;
    output.chorus_mirror_60002C=output.chorus_600010;

    output.updated=true;
    return true;
}

bool Swp00H8PartMegEffectRefresh::write_all_registers(
    const Swp00H8PartMegEffectShadow& shadow,
    Swp00MegRegisterFile& registers,
    Swp00H8PartMegEffectRegisterWriteResult& result,
    std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 Part-MEG refresh tables are not loaded";
        return false;
    }
    if(!shadow.updated) {
        result.skipped_not_updated=true;
        return true;
    }
    const std::array<std::array<std::uint16_t,2>,6> writes{{
        {{0x0230U,shadow.coefficient_600006}},
        {{0x021EU,shadow.coefficient_600008}},
        {{0x0228U,shadow.reverb_60000A}},
        {{0x022AU,shadow.reverb_60000C}},
        {{0x0206U,shadow.chorus_60000E}},
        {{0x020CU,shadow.chorus_600010}}
    }};
    return write_meg_words(writes,registers,result,error);
}

bool Swp00H8PartMegEffectRefresh::write_reverb_registers(
    const Swp00H8PartMegEffectShadow& shadow,
    Swp00MegRegisterFile& registers,
    Swp00H8PartMegEffectRegisterWriteResult& result,
    std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 Part-MEG refresh tables are not loaded";
        return false;
    }
    if(!shadow.updated) {
        result.skipped_not_updated=true;
        return true;
    }
    const std::array<std::array<std::uint16_t,2>,2> writes{{
        {{0x0228U,shadow.reverb_60000A}},
        {{0x022AU,shadow.reverb_60000C}}
    }};
    return write_meg_words(writes,registers,result,error);
}

bool Swp00H8PartMegEffectRefresh::write_chorus_registers(
    const Swp00H8PartMegEffectShadow& shadow,
    Swp00MegRegisterFile& registers,
    Swp00H8PartMegEffectRegisterWriteResult& result,
    std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 Part-MEG refresh tables are not loaded";
        return false;
    }
    if(!shadow.updated) {
        result.skipped_not_updated=true;
        return true;
    }
    const std::array<std::array<std::uint16_t,2>,2> writes{{
        {{0x0206U,shadow.chorus_60000E}},
        {{0x020CU,shadow.chorus_600010}}
    }};
    return write_meg_words(writes,registers,result,error);
}

} // namespace qs300
