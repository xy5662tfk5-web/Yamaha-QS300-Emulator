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

float h8_add_f32(float lhs,float rhs) noexcept {
    volatile float rounded=lhs+rhs;
    return rounded;
}

float h8_sub_f32(float lhs,float rhs) noexcept {
    volatile float rounded=lhs-rhs;
    return rounded;
}

float h8_round_f32(double value) noexcept {
    volatile float rounded=static_cast<float>(value);
    return rounded;
}

bool h8_float_to_integer(float value,std::int32_t& result) noexcept {
    const double promoted=static_cast<double>(value);
    if(!std::isfinite(promoted) || promoted<-2147483648.0 ||
       promoted>=2147483648.0) return false;
    // H8 helper 0x2A00A truncates the absolute significand, then reapplies
    // the sign; C++ conversion to a signed integer has the same truncation.
    result=static_cast<std::int32_t>(value);
    return true;
}

std::uint16_t h8_signed_ten_bit(std::int32_t value) noexcept {
    return static_cast<std::uint16_t>(
        static_cast<std::uint32_t>(value)&0x03FFU);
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
    constexpr std::array<std::pair<std::size_t,std::size_t>,13U> spans{{
        {0x6E6D4U,256U},{0x6F0FEU,256U},{0x70303U,15U},
        {0x72F70U,1U},{0x72F82U,3U},{0x73054U,2U},
        {0x73081U,10U},{0x7309FU,4U},{0x7309BU,1U},
        {kCurveAAddress,kCurveEntryCount*4U},
        {kCurveBAddress,kCurveEntryCount*4U},
        {kSubId5DestinationAddress,3U},{kSubId7DestinationAddress,3U}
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
    for(std::size_t i=0;i<kCurveEntryCount;++i) {
        const auto curve_a_bits=read_be32(rom,kCurveAAddress+i*4U);
        const auto curve_b_bits=read_be32(rom,kCurveBAddress+i*4U);
        std::memcpy(&m_curve_a[i],&curve_a_bits,sizeof(curve_a_bits));
        std::memcpy(&m_curve_b[i],&curve_b_bits,sizeof(curve_b_bits));
    }
    std::copy_n(rom.begin()+kSubId5DestinationAddress,
                m_subid5_destinations.size(),m_subid5_destinations.begin());
    std::copy_n(rom.begin()+kSubId7DestinationAddress,
                m_subid7_destinations.size(),m_subid7_destinations.begin());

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
       !valid_constants(m_subid7_destinations) ||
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
    m_curve_a.fill(0.0F);
    m_curve_b.fill(0.0F);
    m_subid5_destinations.fill(0U);
    m_subid7_destinations.fill(0U);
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

    bool complete=true;

    // Sub-ID 5: H8 0x1BEBC mode 2. The alternate low-R1H path
    // reads 0x6EAFA + 4*(0x4C-R1H), equivalent to curve-B[128-R1H].
    // H8 swaps the product/A stack slots in that path, which also swaps
    // the denominator used by all three binary64 ratios.
    const auto curve_index=static_cast<std::uint8_t>(
        image.auxiliary.family_b[5]&0x00FFU);
    const auto curve_mode_index=static_cast<std::uint8_t>(
        image.auxiliary.family_b[6]&0x00FFU);
    const bool subid5_high_curve=curve_mode_index>=0x40U;
    const auto subid5_subid5_curve_b_index=subid5_high_curve
        ? curve_mode_index
        : static_cast<std::uint8_t>(128U-curve_mode_index);
    const float subid5_curve_a=m_subid5_curve_a[curve_index];
    const float subid5_curve_b=m_subid5_curve_b[subid5_subid5_curve_b_index];
    if(!std::isfinite(subid5_curve_a)||!std::isfinite(subid5_curve_b)) {
        error="QS300 Family-B sub-ID 5 curve table contains a non-finite value";
        return false;
    }
    volatile float product_rounded=subid5_curve_a*subid5_curve_b;
    const double product=static_cast<double>(product_rounded);
    const double denominator=subid5_high_curve
        ? 1.0+static_cast<double>(subid5_curve_a)
        : 1.0+product;
    const std::array<double,3U> numerators=subid5_high_curve
        ? std::array<double,3U>{{
            1.0+product,
            product-1.0,
            1.0-static_cast<double>(subid5_curve_a)
        }}
        : std::array<double,3U>{{
            1.0+static_cast<double>(subid5_curve_a),
            static_cast<double>(subid5_curve_a)-1.0,
            1.0-product
        }};
    std::array<std::uint16_t,3U> subid5_values{};
    for(std::size_t i=0;i<subid5_values.size();++i) {
        const float ratio=static_cast<float>(numerators[i]/denominator);
        // H8 1E24A adds 0.5 for an exact zero, otherwise subtracts 0.5.
        // The converted integer is truncated toward zero and ten-bit masked.
        const double half_adjust=ratio==0.0F?0.5:-0.5;
        const float scaled=static_cast<float>(
            static_cast<double>(ratio)*128.0+half_adjust);
        std::int32_t integer=0;
        if(!h8_float_to_integer(scaled,integer)) {
            error="QS300 Family-B sub-ID 5 quantizer overflowed its H8 integer range";
            return false;
        }
        subid5_values[i]=h8_signed_ten_bit(integer);
    }
    for(std::size_t i=0;i<constant_shadow.size();++i) {
        if(!registers.read_constant_word(i,constant_shadow[i])) {
            error="QS300 selector-1 sub-ID 5 could not refresh constant shadow";
            return false;
        }
    }
    for(std::size_t i=0;i<subid5_values.size();++i)
        constant_shadow[m_subid5_destinations[i]]=subid5_values[i];
    if(!m_writer.write_constant_batch(m_subid5_destinations.data(),
        m_subid5_destinations.size(),constant_shadow,0U,registers,write,error))
        return false;
    result.constant_words_written+=write.words_written;

    // Sub-ID 7: H8 0x1BEBC mode 3, R0L=1. The caller at 0x1A25A
    // supplies auxiliary words 7/8 as R1L/R1H and maps the first three
    // resulting coefficients through 0x72F2E.
    const auto subid7_curve_index=static_cast<std::uint8_t>(
        image.auxiliary.family_b[7]&0x00FFU);
    const auto subid7_curve_mode_index=static_cast<std::uint8_t>(
        image.auxiliary.family_b[8]&0x00FFU);
    const float curve_a=m_curve_a[subid7_curve_index];
    const bool subid7_high_curve=subid7_curve_mode_index>=0x40U;
    // H8 low branch indexes 0x6EAFA + 4*(0x4C-R1H). Since
    // 0x6EAFA == 0x6EA2A + 4*52, that is shared curve-table index
    // 128-R1H. The high branch indexes 0x6EA2A + 4*R1H directly.
    const auto subid7_curve_b_index=subid7_high_curve
        ? subid7_curve_mode_index
        : static_cast<std::uint8_t>(128U-subid7_curve_mode_index);
    const float curve_b=m_curve_b[subid7_curve_b_index];
    if(!std::isfinite(curve_a)||!std::isfinite(curve_b)) {
        error="QS300 Family-B sub-ID 7 curve table contains a non-finite value";
        return false;
    }

    // 0x1C4E6..0x1C5F4 mode 3. The high branch forms
    // (B+A)-(1+A); the low branch reverses those operands to
    // (1+A)-(B+A). The low branch also uses its own operation order
    // for (A-1)-(B+A) and (B-A)-(B+A); preserve H8 binary32 rounding.
    const float one_plus_a=h8_add_f32(1.0F,curve_a);
    const float sum_b_a=h8_add_f32(curve_b,curve_a);
    const float t0=subid7_high_curve
        ? h8_sub_f32(sum_b_a,one_plus_a)
        : h8_sub_f32(one_plus_a,sum_b_a);
    const float t1=subid7_high_curve
        ? h8_sub_f32(h8_sub_f32(curve_a,curve_b),one_plus_a)
        : h8_sub_f32(h8_sub_f32(curve_a,1.0F),sum_b_a);
    const float t2=subid7_high_curve
        ? h8_sub_f32(h8_sub_f32(1.0F,curve_a),one_plus_a)
        : h8_sub_f32(h8_sub_f32(curve_b,curve_a),sum_b_a);

        // The mode-3 finalizer scales its first two intermediates by 128
        // and the third by 512. The first two use the zero-dependent
        // half-step, while the third always subtracts 0.5.
        float q0=h8_round_f32(static_cast<double>(t0)*128.0+
                              (t0==0.0F?0.5:-0.5));
        float q1=h8_round_f32(static_cast<double>(t1)*128.0+
                              (t1==0.0F?0.5:-0.5));
        const float q2=h8_round_f32(static_cast<double>(t2)*512.0-0.5);

        std::int32_t i0=0,i1=0,i2=0;
        if(!h8_float_to_integer(q0,i0)||!h8_float_to_integer(q1,i1)||
           !h8_float_to_integer(q2,i2)) {
            error="QS300 Family-B sub-ID 7 quantizer overflowed its H8 integer range";
            return false;
        }

        // 0x1E418..0x1E4D6 computes binary32 residuals:
        // integer coefficient minus its unrounded (intermediate * scale).
        const float residual0=h8_round_f32(
            static_cast<double>(i0)-static_cast<double>(t0)*128.0);
        const float residual1=h8_round_f32(
            static_cast<double>(i1)-static_cast<double>(t1)*128.0);
        const float residual_sum=h8_add_f32(residual0,residual1);

        // 0x1E4E8..0x1E61E compares the signed residual values.
        // The H8 helpers normalize IEEE sign bits before comparing, so
        // 2A0EC/2A0A0 test r0>r1 (not absolute magnitudes).
        const bool residual0_greater=residual0>residual1;
        if(residual_sum < -0.5F) {
            // 2A0EC is true when r0>r1: carry +1 into coefficient 0;
            // otherwise carry into coefficient 1.
            if(residual0_greater)
                q0=h8_round_f32(static_cast<double>(q0)+1.0);
            else
                q1=h8_round_f32(static_cast<double>(q1)+1.0);
        } else if(residual_sum>=0.5F) {
            // The positive branch uses the same signed compare and
            // subtracts one from the selected coefficient.
            if(residual0_greater)
                q0=h8_round_f32(static_cast<double>(q0)-1.0);
            else
                q1=h8_round_f32(static_cast<double>(q1)-1.0);
        }

        if(!h8_float_to_integer(q0,i0)||!h8_float_to_integer(q1,i1)) {
            error="QS300 Family-B sub-ID 7 corrected coefficient exceeded its H8 integer range";
            return false;
        }
        const std::array<std::uint16_t,3U> values{{
            h8_signed_ten_bit(i0),h8_signed_ten_bit(i1),h8_signed_ten_bit(i2)
        }};
        for(std::size_t i=0;i<constant_shadow.size();++i) {
            if(!registers.read_constant_word(i,constant_shadow[i])) {
                error="QS300 selector-1 sub-ID 7 could not refresh constant shadow";
                return false;
            }
        }
        for(std::size_t i=0;i<values.size();++i)
            constant_shadow[m_subid7_destinations[i]]=values[i];
        if(!m_writer.write_constant_batch(m_subid7_destinations.data(),
            m_subid7_destinations.size(),constant_shadow,0U,registers,write,error))
            return false;
        result.constant_words_written+=write.words_written;

    result.handled=true;
    result.complete=complete;
    return true;
}

} // namespace qs300
