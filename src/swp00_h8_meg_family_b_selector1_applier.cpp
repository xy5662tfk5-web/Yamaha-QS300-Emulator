#include "qs300/swp00_h8_meg_family_b_selector1_applier.hpp"

#include "qs300/swp00_h8_meg_parameter_transforms.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {
namespace {
bool range_ok(std::size_t size,std::size_t address,std::size_t length) noexcept {
    return address<=size && length<=size-address;
}
}

std::uint16_t Swp00H8MegFamilyBSelector1Applier::read_be16(
    const std::vector<std::uint8_t>& rom,std::size_t address) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(rom[address])<<8U) |
         static_cast<std::uint16_t>(rom[address+1U]));
}

std::uint32_t Swp00H8MegFamilyBSelector1Applier::read_be32(
    const std::vector<std::uint8_t>& rom,std::size_t address) noexcept {
    return (static_cast<std::uint32_t>(rom[address])<<24U) |
           (static_cast<std::uint32_t>(rom[address+1U])<<16U) |
           (static_cast<std::uint32_t>(rom[address+2U])<<8U) |
           static_cast<std::uint32_t>(rom[address+3U]);
}

bool Swp00H8MegFamilyBSelector1Applier::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,std::string& error) {
    clear();
    error.clear();
    if(rom.size()!=kRomBytes) {
        error="Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    constexpr std::array<std::pair<std::size_t,std::size_t>,12U> spans{{
        {0x6E6D4U,256U},{0x6F0FEU,256U},{0x70303U,15U},
        {0x72F70U,1U},{0x72F82U,3U},{0x73054U,2U},
        {0x73081U,10U},{0x7309FU,4U},{0x7309BU,1U},
        {kSubId5CurveAAddress,kSubId5CurveEntryCount*4U},
        {kSubId5CurveBAddress,kSubId5CurveEntryCount*4U},
        {kSubId5DestinationAddress,3U}
    }};
    for(const auto& span:spans) {
        if(!range_ok(rom.size(),span.first,span.second)) {
            error="QS300 Family-B selector-1 lookup table is outside SubCPU ROM";
            return false;
        }
    }

    for(std::size_t i=0;i<m_scalar_lut.size();++i)
        m_scalar_lut[i]=read_be16(rom,0x6E6D4U+i*2U);
    for(std::size_t i=0;i<m_phase_lut.size();++i)
        m_phase_lut[i]=read_be16(rom,0x6F0FEU+i*2U);
    std::copy_n(rom.begin()+0x70303U,m_family_b_scale.size(),m_family_b_scale.begin());

    m_scalar_destination=rom[0x72F70U];
    std::copy_n(rom.begin()+0x72F82U,m_parameter1_destinations.size(),
                m_parameter1_destinations.begin());
    std::copy_n(rom.begin()+0x73054U,m_parameter2_destinations.size(),
                m_parameter2_destinations.begin());
    std::copy_n(rom.begin()+0x7309FU,m_default_constant_destinations.size(),
                m_default_constant_destinations.begin());
    m_phase_base1_index=rom[0x73081U];
    std::copy_n(rom.begin()+0x73082U,m_phase_first_destinations.size(),
                m_phase_first_destinations.begin());
    m_phase_base2_index=rom[0x73086U];
    std::copy_n(rom.begin()+0x73087U,m_phase_second_destinations.size(),
                m_phase_second_destinations.begin());
    m_phase_aux_constant_destination=rom[0x7309BU];
    for(std::size_t i=0;i<kSubId5CurveEntryCount;++i) {
        const auto curve_a_bits=read_be32(rom,kSubId5CurveAAddress+i*4U);
        const auto curve_b_bits=read_be32(rom,kSubId5CurveBAddress+i*4U);
        std::memcpy(&m_subid5_curve_a[i],&curve_a_bits,sizeof(curve_a_bits));
        std::memcpy(&m_subid5_curve_b[i],&curve_b_bits,sizeof(curve_b_bits));
    }
    std::copy_n(rom.begin()+kSubId5DestinationAddress,
                m_subid5_destinations.size(),m_subid5_destinations.begin());

    const auto valid_constants=[](const auto& values) {
        return std::all_of(values.begin(),values.end(),
            [](std::uint8_t value){return value<Swp00MegRegisterFile::kConstantRegisterCount;});
    };
    const auto valid_offsets=[](const auto& values) {
        return std::all_of(values.begin(),values.end(),
            [](std::uint8_t value){return value<Swp00MegRegisterFile::kOffsetRegisterCount;});
    };
    if(m_scalar_destination>=0xC0U ||
       !valid_constants(m_parameter1_destinations) ||
       !valid_constants(m_parameter2_destinations) ||
       !valid_constants(m_default_constant_destinations) ||
       !valid_constants(m_subid5_destinations) ||
       !valid_offsets(m_phase_first_destinations) ||
       !valid_offsets(m_phase_second_destinations) ||
       m_phase_base1_index>=0x40U || m_phase_base2_index>=0x40U ||
       m_phase_aux_constant_destination>=0xC0U) {
        clear();
        error="QS300 Family-B selector-1 ROM destination map contains an invalid register index";
        return false;
    }

    for(std::size_t i=1;i<m_scalar_lut.size();++i) {
        if(m_scalar_lut[i]<m_scalar_lut[i-1U] ||
           m_phase_lut[i]<m_phase_lut[i-1U]) {
            clear();
            error="QS300 Family-B selector-1 scalar/phase LUT is not monotonic";
            return false;
        }
    }
    if(m_scalar_lut.front()!=0U || m_scalar_lut.back()!=886U ||
       m_phase_lut.front()!=0U || m_phase_lut.back()!=500U) {
        clear();
        error="QS300 Family-B selector-1 scalar/phase LUT endpoints are invalid";
        return false;
    }
    if(!m_writer.load_normalized_subcpu(rom,error)) {
        clear();
        return false;
    }
    m_ready=true;
    return true;
}

void Swp00H8MegFamilyBSelector1Applier::clear() noexcept {
    m_ready=false;
    m_scalar_lut.fill(0U);
    m_phase_lut.fill(0U);
    m_family_b_scale.fill(0U);
    m_scalar_destination=0U;
    m_parameter1_destinations.fill(0U);
    m_parameter2_destinations.fill(0U);
    m_default_constant_destinations.fill(0U);
    m_phase_base1_index=0U;
    m_phase_first_destinations.fill(0U);
    m_phase_base2_index=0U;
    m_phase_second_destinations.fill(0U);
    m_phase_aux_constant_destination=0U;
    m_subid5_curve_a.fill(0.0F);
    m_subid5_curve_b.fill(0.0F);
    m_subid5_destinations.fill(0U);
    m_writer.clear();
}

bool Swp00H8MegFamilyBSelector1Applier::apply(
    const Swp00MegFirmwareImage& image,Swp00MegRegisterFile& registers,
    Swp00H8FamilyBSelector1ApplyResult& result,std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 Family-B selector-1 applier is not loaded from verified SubCPU ROM";
        return false;
    }
    if(!image.ready) {
        error="QS300 MEG firmware image is not ready for selector-1 expansion";
        return false;
    }
    // This is keyed by the independent H8 global mode byte 0x60004E,
    // not by image.family_b_selector. The verified power-on image has
    // type 0x41/index 8 -> family_b_selector 12, while 0x60004E is 1.
    if(image.family_b_mode!=kPowerOnFamilyBMode)
        return true;

    // H8 0x1A134 calls 0x1BDF2 with 0x0200. 0x1BDF2 indexes the scale
    // table by global mode 0x60004E and computes (0x0200 * ROM[70304]) >> 6.
    const auto startup_value=static_cast<std::uint16_t>(
        (static_cast<std::uint32_t>(0x0200U)*
         m_family_b_scale[kPowerOnFamilyBMode])>>6U);
    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> constant_shadow{};
    for(std::size_t i=0;i<constant_shadow.size();++i) {
        if(!registers.read_constant_word(i,constant_shadow[i])) {
            error="QS300 selector-1 applier could not read the base MEG constant bank";
            return false;
        }
    }
    constant_shadow[m_default_constant_destinations[0]]=startup_value; // ROM 7309F -> 96.
    constant_shadow[m_default_constant_destinations[3]]=startup_value; // ROM 730A2 -> 105.
    const std::array<std::uint8_t,2U> startup_map{{
        m_default_constant_destinations[0],m_default_constant_destinations[3]
    }};
    Swp00H8MegRegisterWriteResult write{};
    if(!m_writer.write_constant_batch(startup_map.data(),startup_map.size(),
        constant_shadow,0U,registers,write,error)) return false;
    result.constant_words_written+=write.words_written;

    // Sub-ID 0: 600285 indexes the scalar ROM LUT; pointer 72F70 selects index 9.
    const auto scalar_input=static_cast<std::uint8_t>(image.auxiliary.family_b[0]&0x00FFU);
    if(scalar_input>=m_scalar_lut.size()) {
        error="QS300 selector-1 scalar input exceeds the 128-entry ROM LUT";
        return false;
    }
    for(std::size_t i=0;i<constant_shadow.size();++i) {
        if(!registers.read_constant_word(i,constant_shadow[i])) {
            error="QS300 selector-1 applier could not refresh constant shadow";
            return false;
        }
    }
    constant_shadow[m_scalar_destination]=m_scalar_lut[scalar_input];
    const std::array<std::uint8_t,1U> scalar_map{{m_scalar_destination}};
    if(!m_writer.write_constant_batch(scalar_map.data(),scalar_map.size(),
        constant_shadow,0U,registers,write,error)) return false;
    result.constant_words_written+=write.words_written;

    // Sub-ID 1: SHLL.B on the low byte of 600287, then 1F5FE (x 0x80 / 0x7F).
    const auto raw_parameter1=static_cast<std::uint8_t>(
        image.auxiliary.family_b[1]&0x00FFU);
    const auto shifted_parameter1=static_cast<std::uint8_t>(
        static_cast<std::uint16_t>(raw_parameter1)<<1U);
    const auto parameter1_value=Swp00H8MegParameterTransforms::unsigned_128_over_127(
        shifted_parameter1);
    for(std::size_t i=0;i<constant_shadow.size();++i) {
        if(!registers.read_constant_word(i,constant_shadow[i])) {
            error="QS300 selector-1 applier could not refresh constant shadow";
            return false;
        }
    }
    for(const auto destination:m_parameter1_destinations)
        constant_shadow[destination]=parameter1_value;
    if(!m_writer.write_constant_batch(m_parameter1_destinations.data(),
        m_parameter1_destinations.size(),constant_shadow,0U,registers,write,error))
        return false;
    result.constant_words_written+=write.words_written;

    // Sub-ID 2: 600288 -> 1BD3A; H8 writes the two destination indexes in ROM order.
    const auto parameter2_value=Swp00H8MegParameterTransforms::centered_94_over_16(
        image.auxiliary.family_b[2]);
    for(std::size_t i=0;i<constant_shadow.size();++i) {
        if(!registers.read_constant_word(i,constant_shadow[i])) {
            error="QS300 selector-1 applier could not refresh constant shadow";
            return false;
        }
    }
    for(const auto destination:m_parameter2_destinations)
        constant_shadow[destination]=parameter2_value;
    if(!m_writer.write_constant_batch(m_parameter2_destinations.data(),
        m_parameter2_destinations.size(),constant_shadow,0U,registers,write,error))
        return false;
    result.constant_words_written+=write.words_written;

    // Sub-ID E: phase table and SWP00 offset expansion (1A494..1A66C).
    const auto phase_index=image.auxiliary.family_b[3];
    if(phase_index>=m_phase_lut.size()) {
        error="QS300 selector-1 phase index exceeds the 128-entry ROM LUT";
        return false;
    }
    const auto phase_increment=Swp00H8MegParameterTransforms::multiply_0x468f_shift_12(
        m_phase_lut[phase_index]);
    result.phase_lut_index=static_cast<std::uint8_t>(phase_index);
    result.phase_increment=static_cast<std::uint16_t>(phase_increment);

    // The loader keeps raw H8 RAM 0x6001E4 words separately from the
    // already-biased hardware register image. H8 reads this raw shadow,
    // then writer 0x27908 applies the ROM bias exactly once.
    const auto first_base=image.offset_shadow[m_phase_base1_index];
    const auto state6002a0=image.auxiliary.family_b[14];
    const bool special=state6002a0==1U;
    const auto state600054=kPowerOnState600054;
    const auto state600056=kPowerOnState600056;
    std::uint16_t second_base=0U;
    if(special) {
        // H8 word arithmetic wraps at 16 bits, then SHLR.W is logical.
        const auto delta=static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(state600056)-state600054-1U);
        second_base=static_cast<std::uint16_t>((delta>>1U)+1U);
    }
    constant_shadow.fill(0U);
    for(std::size_t i=0;i<constant_shadow.size();++i) {
        if(!registers.read_constant_word(i,constant_shadow[i])) {
            error="QS300 selector-1 applier could not refresh constant shadow";
            return false;
        }
    }
    constant_shadow[m_phase_aux_constant_destination]=special?0U:0x0200U;
    const std::array<std::uint8_t,1U> phase_constant_map{{
        m_phase_aux_constant_destination
    }};
    if(!m_writer.write_constant_batch(phase_constant_map.data(),
        phase_constant_map.size(),constant_shadow,0U,registers,write,error))
        return false;
    result.constant_words_written+=write.words_written;

    auto offset_shadow=image.offset_shadow;
    offset_shadow[m_phase_base2_index]=second_base;
    constexpr std::array<std::uint16_t,4U> increments{{1U,2U,0x41U,0x42U}};
    for(std::size_t i=0;i<increments.size();++i) {
        offset_shadow[m_phase_first_destinations[i]]=static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(first_base)+phase_increment+increments[i]);
        offset_shadow[m_phase_second_destinations[i]]=static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(second_base)+phase_increment+increments[i]);
    }
    std::array<std::uint8_t,5U> second_map{{
        m_phase_base2_index,m_phase_second_destinations[0],
        m_phase_second_destinations[1],m_phase_second_destinations[2],
        m_phase_second_destinations[3]
    }};
    if(!m_writer.write_offset_batch(m_phase_first_destinations.data(),
        m_phase_first_destinations.size(),offset_shadow,state600054,state600056,
        0U,registers,write,error)) return false;
    result.offset_words_written+=write.words_written;
    if(!m_writer.write_offset_batch(second_map.data(),second_map.size(),
        offset_shadow,state600054,state600056,0U,registers,write,error))
        return false;
    result.offset_words_written+=write.words_written;

    // Sub-ID 5: H8 0x1BEBC mode 2. The verified branch requires
    // R1H >= 0x40 and calculates three normalized ratios from binary32
    // ROM curve values. The H8 2A25E multiply is rounded to binary32;
    // the following 1.0 +/- and division operations use binary64, then
    // 29E02 rounds each result back to binary32.
    const auto curve_index=static_cast<std::uint8_t>(
        image.auxiliary.family_b[5]&0x00FFU);
    const auto curve_mode_index=static_cast<std::uint8_t>(
        image.auxiliary.family_b[6]&0x00FFU);
    if(curve_mode_index>=0x40U) {
        const float curve_a=m_subid5_curve_a[curve_index];
        const float curve_b=m_subid5_curve_b[curve_mode_index];
        if(!std::isfinite(curve_a)||!std::isfinite(curve_b)) {
            error="QS300 Family-B sub-ID 5 curve table contains a non-finite value";
            return false;
        }
        volatile float product_rounded=curve_a*curve_b;
        const double product=static_cast<double>(product_rounded);
        const double denominator=1.0+static_cast<double>(curve_a);
        const std::array<double,3U> numerators{{
            1.0+product,
            1.0-product,
            1.0-static_cast<double>(curve_a)
        }};
        std::array<std::uint16_t,3U> values{};
        for(std::size_t i=0;i<values.size();++i) {
            const float ratio=static_cast<float>(numerators[i]/denominator);
            // H8 1E24A multiplies by 128, applies a sign-dependent half
            // adjustment, converts to integer, then masks to ten bits.
            const double half_adjust=std::signbit(ratio)?-0.5:0.5;
            const float scaled=static_cast<float>(
                static_cast<double>(ratio)*128.0+half_adjust);
            const auto integer=static_cast<std::int32_t>(scaled);
            values[i]=static_cast<std::uint16_t>(
                static_cast<std::uint32_t>(integer)&0x03FFU);
        }
        for(std::size_t i=0;i<constant_shadow.size();++i) {
            if(!registers.read_constant_word(i,constant_shadow[i])) {
                error="QS300 selector-1 sub-ID 5 could not refresh constant shadow";
                return false;
            }
        }
        for(std::size_t i=0;i<values.size();++i)
            constant_shadow[m_subid5_destinations[i]]=values[i];
        if(!m_writer.write_constant_batch(m_subid5_destinations.data(),
            m_subid5_destinations.size(),constant_shadow,0U,registers,write,error))
            return false;
        result.constant_words_written+=write.words_written;
    }

    result.handled=true;
    // Sub-ID 7 remains unported, so do not advertise a full image.
    result.complete=false;
    return true;
}

} // namespace qs300
