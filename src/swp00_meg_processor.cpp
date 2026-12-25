// license:BSD-3-Clause
// Copyright (C) MAME contributors; SWP00 MEG DSP path adapted from
// Olivier Galibert's src/devices/sound/swp00.cpp.
// The MEG algorithm is a software reimplementation of Yamaha SWP00 effects.

#include "qs300/swp00_meg_processor.hpp"

#include <algorithm>
#include <cstdint>

namespace qs300 {

void Swp00MegProcessor::reset() noexcept {
    m_rev_buffer.fill(0);
    m_cho_buffer.fill(0);
    m_var_buffer.fill(0);
    m_offset.fill(0);
    m_const.fill(0);
    m_sample_counter = 0;
    m_buffer_offset = 0;
    m_meg_control = 0;
    m_configured = false;

    m_rev_vol = m_cho_vol = m_var_vol = 0;
    m_var_lfo_phase = 0;
    m_var_lfo_h_1 = m_var_lfo_h_2 = 0;
    m_var_lfo1a = m_var_lfo2a = m_var_lfo3a = m_var_lfo4a = 0;
    m_var_filter_1 = m_var_filter_2 = m_var_filter_3 = 0;
    m_var_filter_l_1 = m_var_filter_l_2 = m_var_filter_l_3 = 0;
    m_var_filter_r_1 = m_var_filter_r_2 = m_var_filter_r_3 = 0;
    m_var_filter2_1 = m_var_filter2_2a = m_var_filter2_2b = 0;
    m_var_filter2_3a = m_var_filter2_3b = m_var_filter2_4 = 0;
    m_var_filter3_1 = m_var_filter3_2 = 0;
    m_var_filterp_l_1 = m_var_filterp_l_2 = m_var_filterp_l_3 = 0;
    m_var_filterp_l_4 = m_var_filterp_l_5 = m_var_filterp_l_6 = 0;
    m_var_filterp_r_1 = m_var_filterp_r_2 = m_var_filterp_r_3 = 0;
    m_var_filterp_r_4 = m_var_filterp_r_5 = m_var_filterp_r_6 = 0;
    m_var_h1 = m_var_h2 = m_var_h3 = m_var_h4 = 0;
    m_cho_lfo_phase = 0;
    m_cho_filter_l_1 = m_cho_filter_l_2 = m_cho_filter_l_3 = 0;
    m_cho_filter_r_1 = m_cho_filter_r_2 = m_cho_filter_r_3 = 0;
    m_rev_filter_1 = m_rev_filter_2 = m_rev_filter_3 = 0;
    m_rev_hist_a = m_rev_hist_b = m_rev_hist_c = m_rev_hist_d = 0;
}

bool Swp00MegProcessor::load_registers(const Swp00MegRegisterFile& registers) noexcept {
    std::array<std::uint16_t, 0x40> offsets{};
    std::array<std::uint16_t, 0xC0> constants{};
    for (std::size_t i = 0; i < offsets.size(); ++i) {
        if (!registers.read_offset_word(i, offsets[i]))
            return false;
    }
    for (std::size_t i = 0; i < constants.size(); ++i) {
        if (!registers.read_constant_word(i, constants[i]))
            return false;
    }

    reset();
    m_offset = offsets;
    m_const = constants;
    m_meg_control = registers.meg_control();
    m_configured = true;
    return true;
}

bool Swp00MegProcessor::update_registers(const Swp00MegRegisterFile& registers) noexcept {
    std::array<std::uint16_t, 0x40> offsets{};
    std::array<std::uint16_t, 0xC0> constants{};
    for (std::size_t i = 0; i < offsets.size(); ++i) {
        if (!registers.read_offset_word(i, offsets[i]))
            return false;
    }
    for (std::size_t i = 0; i < constants.size(); ++i) {
        if (!registers.read_constant_word(i, constants[i]))
            return false;
    }

    // Preserve the MEG's delay RAM, LFO phase, and filter histories.
    m_offset = offsets;
    m_const = constants;
    m_meg_control = registers.meg_control();
    m_configured = true;
    return true;
}

Swp00MegProcessor::s32 Swp00MegProcessor::arithmetic_shift_right(
    s64 value, unsigned bits) noexcept {
    if (bits == 0U)
        return static_cast<s32>(value);
    const auto divisor = s64{1} << bits;
    const auto shifted = value >= 0
        ? value / divisor
        : -(((-value) + divisor - 1) / divisor);
    return static_cast<s32>(shifted);
}

Swp00MegProcessor::s32 Swp00MegProcessor::rext(int reg) const noexcept {
    const s32 value = static_cast<s32>(m_const[static_cast<std::size_t>(reg)] & 0x03FFU);
    return value > 0x0200 ? value - 0x0400 : value;
}

Swp00MegProcessor::s32 Swp00MegProcessor::m7v(s32 value, s32 mult) noexcept {
    return arithmetic_shift_right(static_cast<s64>(value) * mult, 7U);
}

Swp00MegProcessor::s32 Swp00MegProcessor::m7(s32 value, int reg) const noexcept {
    return m7v(value, rext(reg));
}

Swp00MegProcessor::s32 Swp00MegProcessor::m9v(s32 value, s32 mult) noexcept {
    return arithmetic_shift_right(static_cast<s64>(value) * mult, 9U);
}

Swp00MegProcessor::s32 Swp00MegProcessor::m9(s32 value, int reg) const noexcept {
    return m9v(value, rext(reg));
}

template <std::size_t Size>
Swp00MegProcessor::s32 Swp00MegProcessor::DelayBlock<Size>::r(int offreg) const noexcept {
    const auto index = (m_owner->m_buffer_offset +
        m_owner->m_offset[static_cast<std::size_t>(offreg / 3)]) &
        static_cast<u32>(Size - 1U);
    return m_buffer[index];
}

template <std::size_t Size>
void Swp00MegProcessor::DelayBlock<Size>::w(int offreg, s32 value) const noexcept {
    const auto index = (m_owner->m_buffer_offset +
        m_owner->m_offset[static_cast<std::size_t>(offreg / 3)]) &
        static_cast<u32>(Size - 1U);
    m_buffer[index] = value;
}

template <std::size_t Size>
Swp00MegProcessor::s32 Swp00MegProcessor::DelayBlock<Size>::rlfo(
    int offreg, u32 phase, s32 delta_phase, int levelreg) const noexcept {
    const u32 phase_value = Swp00MegProcessor::lfo_wrap(
        static_cast<s32>(phase), delta_phase);
    const u64 lfo_offset = static_cast<u64>(phase_value) *
        static_cast<u64>(static_cast<std::uint32_t>(m_owner->rext(levelreg)));
    const u32 integer_offset = static_cast<u32>(lfo_offset >> 22U);
    const s32 fraction = static_cast<s32>(lfo_offset & 0x3FFFFFU);
    const u32 position = m_owner->m_buffer_offset +
        m_owner->m_offset[static_cast<std::size_t>(offreg / 3)] + integer_offset;
    const s32 value0 = m_buffer[position & static_cast<u32>(Size - 1U)];
    const s32 value1 = m_buffer[(position + 1U) & static_cast<u32>(Size - 1U)];
    return static_cast<s32>((static_cast<s64>(value1) * fraction +
        static_cast<s64>(value0) * (0x400000 - fraction)) >> 22U);
}

template <std::size_t Size>
Swp00MegProcessor::s32 Swp00MegProcessor::DelayBlock<Size>::rlfo2(
    int offreg, s32 offset) const noexcept {
    const auto integer_offset = static_cast<u32>(
        Swp00MegProcessor::arithmetic_shift_right(offset, 11U));
    const s32 fraction = offset & 0x7FF;
    const u32 position = m_owner->m_buffer_offset +
        m_owner->m_offset[static_cast<std::size_t>(offreg / 3)] + integer_offset;
    const s32 value0 = m_buffer[position & static_cast<u32>(Size - 1U)];
    const s32 value1 = m_buffer[(position + 1U) & static_cast<u32>(Size - 1U)];
    return static_cast<s32>((static_cast<s64>(value1) * fraction +
        static_cast<s64>(value0) * (0x800 - fraction)) >> 11U);
}

Swp00MegProcessor::s32 Swp00MegProcessor::lfo_get_step(int reg) const noexcept {
    const auto value = m_const[static_cast<std::size_t>(reg)];
    const u32 exponent = (value >> 7U) & 7U;
    return static_cast<s32>((value & 0x7FU) << (exponent == 7U ? 15U : exponent));
}

void Swp00MegProcessor::lfo_step(u32& phase, int reg) const noexcept {
    phase = (phase + static_cast<u32>(lfo_get_step(reg))) & 0x7FFFFFU;
}

Swp00MegProcessor::s32 Swp00MegProcessor::lfo_saturate(s32 phase) noexcept {
    if (phase < -0x400000)
        return -0x400000;
    if (phase >= 0x400000)
        return 0x3FFFFF;
    return phase;
}

Swp00MegProcessor::u32 Swp00MegProcessor::lfo_wrap(s32 phase, s32 delta_phase) noexcept {
    const auto shifted = static_cast<s64>(phase) - static_cast<s64>(delta_phase) * 8192;
    s32 value = static_cast<s32>(static_cast<u32>(shifted) & 0x7FFFFFU);
    if ((value & 0x400000) != 0)
        value ^= 0x7FFFFF;
    return static_cast<u32>(value);
}

void Swp00MegProcessor::filtered_lfo_step(
    s32& position, s32 phase, int delta_reg, int post_delta_reg,
    int scale_reg, int feedback_reg) const noexcept {
    const s32 wrapped = delta_reg == -1 ? phase : static_cast<s32>(
        lfo_wrap(phase, rext(delta_reg)));
    const s32 phase1 = lfo_saturate(wrapped - rext(post_delta_reg) * 8192);
    const s64 phase2 = static_cast<s64>(lfo_get_step(scale_reg)) * phase1 +
        static_cast<s64>(0x400000 - lfo_get_step(feedback_reg)) * position;
    position = arithmetic_shift_right(phase2, 22U);
}

Swp00MegProcessor::s32 Swp00MegProcessor::alfo(
    u32 phase, s32 delta_phase, int level_reg, int offset_reg, bool subtract) const noexcept {
    const u32 lfo_phase = lfo_wrap(static_cast<s32>(phase), delta_phase);
    s32 offset = rext(offset_reg);
    if (subtract)
        offset = -offset;
    const s32 base = static_cast<s32>(
        (static_cast<s64>(lfo_phase) * rext(level_reg)) >> 19U) + offset * 8;
    s32 amplitude = ((base & 0x1FF) | 0x200) << ((base >> 9) & 15);
    amplitude = arithmetic_shift_right(amplitude, 8U);
    if (amplitude <= -0x200)
        amplitude = -0x1FF;
    else if (amplitude >= 0x200)
        amplitude = 0x200;
    return amplitude;
}

Swp00MegProcessor::s32 Swp00MegProcessor::lfo_mod(s32 phase, int scale_reg) const noexcept {
    return arithmetic_shift_right(m9(phase, scale_reg), 13U) + 0x200;
}

Swp00MegProcessor::s32 Swp00MegProcessor::lfo_scale(s32 phase, int scale_reg) const noexcept {
    return lfo_saturate((phase - rext(scale_reg) * 8192) * 4);
}

Swp00MegProcessor::s32 Swp00MegProcessor::lfo_wrap_reg(s32 phase, int delta_reg) const noexcept {
    return static_cast<s32>(lfo_wrap(phase, rext(delta_reg)));
}

Swp00MegProcessor::s32 Swp00MegProcessor::saturate(s32 value) const noexcept {
    if (value <= -0x20000)
        return -0x20000;
    if (value > 0x1FFFF)
        return 0x1FFFF;
    return value;
}

Swp00MegOutput Swp00MegProcessor::process(const Swp00ChannelBus& input) noexcept {
    // Until firmware-derived MEG words are supplied, keep the experimental
    // reference voice path audible and dry. This is a bypass, not a DSP preset.
    if (!m_configured)
        return {input.dry_left, input.dry_right};

    const DelayBlock<0x20000> brev(this, m_rev_buffer);
    const DelayBlock<0x8000> bcho(this, m_cho_buffer);
    const DelayBlock<0x20000> bvar(this, m_var_buffer);

    s32 dry_l = input.dry_left;
    s32 dry_r = input.dry_right;
    s32 rev = input.reverb;
    s32 cho_l = input.chorus_left;
    s32 cho_r = input.chorus_right;
    s32 var_l = input.variation_left;
    s32 var_r = input.variation_right;

		// Variation block
		//   Update the output volume
		m_var_vol = m9(m_var_vol, 0xbd) + m_const[0xbc];

		//   Scale the input
		var_l = m7(var_l, 0x04);
		var_r = m7(var_r, 0x07);

		//   Split depending on the variant selected
		s32 var_out_l = 0, var_out_r = 0;

		switch(m_meg_control & 0xc0) {
		case 0x00: {
			// Used by:
			// - 2-band EQ
			// - Auto Pan
			// - Celeste
			// - Chorus
			// - Delays
			// - Flanger
			// - Rotary Speaker
			// - Symphonic
			// - Tremolo

			// Two stages of filtering
			s32 var_filter_l_2 = m7(m_var_filter_l_1, 0x7e) + m7(var_l, 0x7f)          + m9(m_var_filter_l_2, 0x80);
			s32 var_filtered_l = m7(m_var_filter_l_2, 0xa7) + m7(var_filter_l_2, 0xa8) + m9(m_var_filter_l_3, 0xa9);

			m_var_filter_l_1 = var_l;
			m_var_filter_l_2 = var_filter_l_2;
			m_var_filter_l_3 = var_filtered_l;

			s32 var_filter_r_2 = m7(m_var_filter_r_1, 0x98) + m7(var_r, 0x99)          + m9(m_var_filter_r_2, 0x9a);
			s32 var_filtered_r = m7(m_var_filter_r_2, 0x9b) + m7(var_filter_r_2, 0x9c) + m9(m_var_filter_r_3, 0x9d);

			m_var_filter_r_1 = var_r;
			m_var_filter_r_2 = var_filter_r_2;
			m_var_filter_r_3 = var_filtered_r;

			// Rest is like, complex and stuff
			lfo_step(m_var_lfo_phase, 0x77);
			// The LFO accumulator wraps at 23 bits, so this signed view is
			// always non-negative and safely within int32_t.
			const s32 variation_phase = static_cast<s32>(m_var_lfo_phase);
			s32 var_lfo_phase_2 = m7(m7(variation_phase, 0x6d), 0x70) & 0x7fffff;

			filtered_lfo_step(m_var_lfo1a, variation_phase, 0x6e, 0x6f, 0x72, 0x71);
			filtered_lfo_step(m_var_lfo2a, variation_phase, 0x79, 0x7a, 0x7c, 0x7b);
			filtered_lfo_step(m_var_lfo3a, variation_phase, 0x88, 0x89, 0x8b, 0x8a);

			s32 lfo1b = lfo_scale(m_var_lfo1a, 0x73);
			s32 lfo2b = lfo_scale(m_var_lfo1a, 0x7d);
			s32 lfo3b = lfo_scale(m_var_lfo1a, 0x8c);

			s32 lfo1c = lfo_wrap_reg(var_lfo_phase_2, 0x74);
			s32 lfo2c = lfo_wrap_reg(var_lfo_phase_2, 0x84);
			s32 lfo3c = lfo_wrap_reg(var_lfo_phase_2, 0x8d);

			filtered_lfo_step(m_var_lfo4a, lfo3c, -1, 0x8e, 0x90, 0x8f);
			s32 lfo4b = lfo_scale(m_var_lfo4a, 0x91);

			s32 tap1 = bvar.rlfo2(0x78, m9(lfo1b, 0x75) + m9(lfo1c, 0x76));
			s32 tap2 = bvar.rlfo2(0x87, m9(lfo2b, 0x85) + m9(lfo2c, 0x86));
			s32 tap3 = bvar.rlfo2(0x99, m9(lfo3b, 0x95) + m9(lfo3c, 0x96));
			s32 tap4 = bvar.rlfo2(0xa8, m9(lfo4b, 0xa5));

			s32 mod1 = lfo_mod(lfo1b, 0x83);
			s32 mod2 = lfo_mod(lfo2b, 0x94);
			s32 mod3 = lfo_mod(lfo3b, 0xa4);

			m_var_lfo_h_1 = m9(m_var_lfo_h_1, 0x9e) + m9(tap1, 0x9f);
			m_var_lfo_h_2 = m9(m_var_lfo_h_2, 0xa0) + m9(tap1, 0xa1);

			bvar.w(0xae, var_filtered_l + m9(var_filtered_r, 0xaa) + m9(m_var_lfo_h_1, 0xab) + m9(m_var_lfo_h_2, 0xac));
			bvar.w(0xb1,                  m9(var_filtered_r, 0xad) + m9(m_var_lfo_h_1, 0xae) + m9(m_var_lfo_h_2, 0xaf));

			var_out_l = m9(var_filtered_l, 0xb2) + m9(var_filtered_r, 0xb3) + m9(m9v(tap2, mod1), 0xb4) + m9(m9v(tap3, mod3), 0xb5) + m9(tap4, 0xb6);
			var_out_r = m9(var_filtered_l, 0xb7) + m9(var_filtered_r, 0xb8) + m9(m9v(tap2, mod2), 0xb9) + m9(m9v(tap3, mod3), 0xba) + m9(tap4, 0xbb);

			break;
		}

		case 0x40: {
			// Used by:
			// - Phaser

			// Two stages of filtering
			s32 var_filter_l_2 = m7(m_var_filter_l_1, 0x6d) + m7(var_l, 0x6e)          + m9(m_var_filter_l_2, 0x6f);
			s32 var_filtered_l = m7(m_var_filter_l_2, 0x70) + m7(var_filter_l_2, 0x71) + m9(m_var_filter_l_3, 0x72);

			m_var_filter_l_1 = var_l;
			m_var_filter_l_2 = var_filter_l_2;
			m_var_filter_l_3 = var_filtered_l;
			s32 var_filter_r_2 = m7(m_var_filter_r_1, 0x73) + m7(var_r, 0x74)          + m9(m_var_filter_r_2, 0x75);
			s32 var_filtered_r = m7(m_var_filter_r_2, 0x76) + m7(var_filter_r_2, 0x77) + m9(m_var_filter_r_3, 0x78);

			m_var_filter_r_1 = var_r;
			m_var_filter_r_2 = var_filter_r_2;
			m_var_filter_r_3 = var_filtered_r;

			// A very funky amplitude lfo with a lot of stages
			s32 var_raw_l = m9(m_var_filterp_l_4, 0x7b) + m9(m_var_filterp_l_5, 0x7c) + m9(m_var_filterp_l_6, 0x7d);
			s32 var_raw_r = m9(m_var_filterp_r_4, 0x7e) + m9(m_var_filterp_r_5, 0x7f) + m9(m_var_filterp_r_6, 0x80);

			s32 var_o_l = m9(var_raw_l, 0xa3) + m9(m_var_filterp_r_3, 0xa4) + m9(m_var_filterp_r_5, 0xa5);
			s32 var_o_r = m9(var_raw_r, 0xa7);

			lfo_step(m_var_lfo_phase, 0x79);
			s32 alfo_l = 0x200 - alfo(m_var_lfo_phase, 0,             0x83, 0x82, false);
			s32 alfo_r = 0x200 - alfo(m_var_lfo_phase, m_const[0x9c], 0x9e, 0x9d, false);

			s32 var_l_1 = m9(var_filtered_l, 0x84) + m9(var_filtered_r, 0x85) + m9(var_raw_l, 0x86) + m9(var_raw_r, 0x87);
			s32 var_l_2 = m_var_filterp_l_1 + m9v(m_var_filterp_l_2 - var_l_1, alfo_l);
			m_var_filterp_l_1 = var_l_1;
			s32 var_l_3 = m_var_filterp_l_2 + m9v(m_var_filterp_l_3 - var_l_2, alfo_l);
			m_var_filterp_l_2 = var_l_2;
			s32 var_l_4 = m_var_filterp_l_3 + m9v(m_var_filterp_l_4 - var_l_3, alfo_l);
			m_var_filterp_l_3 = var_l_3;
			s32 var_l_5 = m_var_filterp_l_4 + m9v(m_var_filterp_l_5 - var_l_4, alfo_l);
			m_var_filterp_l_4 = var_l_4;
			m_var_filterp_l_6 = m_var_filterp_l_5 + m9v(m_var_filterp_l_6 - var_l_5, alfo_l);
			m_var_filterp_l_5 = var_l_5;

			s32 var_r_1 = m9(var_filtered_r, 0x9f) + m9(var_raw_l, 0xa0) + m9(var_raw_r, 0xa1);
			s32 var_r_2 = m_var_filterp_r_1 + m9v(m_var_filterp_r_2 - var_r_1, alfo_r);
			m_var_filterp_r_1 = var_r_1;
			s32 var_r_3 = m_var_filterp_r_2 + m9v(m_var_filterp_r_3 - var_r_2, alfo_r);
			m_var_filterp_r_2 = var_r_2;
			s32 var_r_4 = m_var_filterp_r_3 + m9v(m_var_filterp_r_4 - var_r_3, alfo_r);
			m_var_filterp_r_3 = var_r_3;
			s32 var_r_5 = m_var_filterp_r_4 + m9v(m_var_filterp_r_5 - var_r_4, alfo_r);
			m_var_filterp_r_4 = var_r_4;
			m_var_filterp_r_6 = m_var_filterp_r_5 + m9v(m_var_filterp_r_6 - var_r_5, alfo_r);
			m_var_filterp_r_5 = var_r_5;

			var_out_l = var_o_l + m9(var_filtered_l, 0xa2);
			var_out_r = var_o_r + m9(var_filtered_r, 0xa6);
			break;
		}

		case 0x80: {
			// Used by:
			// - 3-band EQ
			// - Amp simulation
			// - Distortion
			// - Gating

			// Compute a center value
			s32 var_m = m9(var_l, 0x6d) + m9(var_r, 0x6e);

			// Two stages of filtering on the center value
			s32 var_filter_2 = m7(m_var_filter_1, 0x6f) + m7(var_m, 0x70)        + m9(m_var_filter_2, 0x71);
			s32 var_filtered = m7(m_var_filter_2, 0x72) + m7(var_filter_2, 0x73) + m9(m_var_filter_3, 0x74);

			m_var_filter_1 = var_m;
			m_var_filter_2 = var_filter_2;
			m_var_filter_3 = var_filtered;

			// Gating/ER reverb injection with some filtering
			bvar.w(0x7e, m9(bvar.r(0x6c), 0x7b) + m9(var_m, 0x7c));
			s32 tap0 = m7(bvar.r(0x6c), 0x7e) + m7(var_m, 0x7f);
			bvar.w(0x84, m9(bvar.r(0x78), 0x81) + m9(tap0, 0x82));

			s32 var_f3_1 = bvar.r(0x6f);
			s32 var_f3_2 = m7(m_var_filter2_1, 0x77) + m7(var_f3_1, 0x78) + m9(m_var_filter3_2, 0x79);
			bvar.w(0x87, m7(bvar.r(0x78), 0x84) + m7(tap0, 0x85) + m9(var_f3_2, 0x86));

			m_var_filter3_1 = var_f3_1;
			m_var_filter3_2 = var_f3_2;

			// Multi-tap on reverb
			s32 tap1 = m9(bvar.r(0x6f), 0x99) + m9(bvar.r(0x72), 0x9a) + m9(bvar.r(0x75), 0x9b) + m9(bvar.r(0x8d), 0x9c) + m9(bvar.r(0x90), 0x9d) + m9(bvar.r(0x93), 0x9e) + m9(bvar.r(0x96), 0x9f);
			s32 tap2 = m9(bvar.r(0x9f), 0xb4) + m9(bvar.r(0xa2), 0xb5) + m9(bvar.r(0xa5), 0xb6) + m9(bvar.r(0xa8), 0xb7) + m9(bvar.r(0xab), 0xb8) + m9(bvar.r(0xae), 0xb9) + m9(bvar.r(0xb1), 0xba);

			bvar.w(0xb7, tap1);
			bvar.w(0xba, tap2);

			s32 tap2b = tap2 + m9(brev.r(0xb4), 0xbb);
			bvar.w(0x8a, m9(bvar.r(0x7b), 0x88) + m9(tap2b, 0x89));
			s32 var_gate_l = m7(bvar.r(0x7b), 0x8b) + m7(tap2b, 0x8c);

			s32 tap1b = tap1 + m9(brev.r(0x99), 0xa0);
			bvar.w(0x9c, m9(bvar.r(0x81), 0x8e) + m9(tap1b, 0x8f));
			s32 var_gate_r = m7(bvar.r(0x7b), 0x8b) + m7(tap1b, 0x8c);

			// Distortion stage
			s32 dist1 = saturate(m7(var_filtered, 0x76));
			s32 dist2 = saturate(m7(dist1,        0x83));
			s32 dist3 = saturate(m7(dist2,        0x87));
			s32 dist4 = saturate(m7(dist3,        0x8a));
			s32 dist5 = saturate(m7(dist4,        0x8d));
			s32 dist6 = saturate(m7(dist5,        0x90));
			s32 disto = m9(m9(dist1, 0x91) + m9(dist2, 0x92) + m9(dist3, 0x93) + m9(dist4, 0x94) + m9(dist5, 0x95) + m9(dist6, 0x96), 0xa1);

			// Filtering again, 3 stages
			s32 var_f2_2 = m7(m_var_filter2_1, 0xa2) + m7(disto, 0xa3) + m9(m_var_filter2_2a, 0xa4);
			s32 var_f2_3 = m7(m_var_filter2_3b, 0xa5) + m7(m_var_filter2_3a, 0xa6) + m7(m_var_filter2_2b, 0xa7) + m7(m_var_filter2_2a, 0xa8) + m7(var_f2_2, 0xa9);
			s32 var_f2_4 = m7(m_var_filter2_3a, 0xaa) + m7(var_f2_3, 0xab) + m9(m_var_filter2_4, 0xac);

			m_var_filter2_1 = disto;
			m_var_filter2_2b = m_var_filter2_2a;
			m_var_filter2_2a = var_f2_2;
			m_var_filter2_3b = m_var_filter2_3a;
			m_var_filter2_3a = var_f2_3;
			m_var_filter2_4 = var_f2_4;

			// Mix in both paths
			var_out_l = m9(var_l, 0xad) + m9(var_gate_l, 0xaf) + m9(var_f2_4, 0xb0);
			var_out_r = m9(var_r, 0xb1) + m9(var_gate_r, 0xb2) + m9(var_f2_4, 0xb3);

			break;
		}

		case 0xc0: {
			// Used by:
			// - Auto wah
			// - Hall
			// - Karaoke
			// - Plate
			// - Room
			// - Stage

			// Compute a center value
			s32 var_m   = m9(var_l, 0x6d) + m9(var_r, 0x6e);

			// Two stages of filtering on the center value
			s32 var_filter_2 = m7(m_var_filter_1, 0x6f) + m7(var_m, 0x70)        + m9(m_var_filter_2, 0x71);
			s32 var_filtered = m7(m_var_filter_2, 0x72) + m7(var_filter_2, 0x73) + m9(m_var_filter_3, 0x74);
			m_var_filter_1 = var_m;
			m_var_filter_2 = var_filter_2;
			m_var_filter_3 = var_filtered;

			// Inject in the reverb buffer and loop with filtering
			s32 tap1a = bvar.r(0x6c); // 36 v19
			s32 tap1b = bvar.r(0x6f); // 37 v21
			s32 tap1c = bvar.r(0x72); // 38 v27

			bvar.w(0x75, var_filtered    + m9(tap1a, 0x75));
			bvar.w(0x78, m9(tap1b, 0x76) + m9(tap1a, 0x77));

			s32 tap2a = m7(tap1b, 0x78) + m7(tap1a, 0x79);

			bvar.w(0x7b, m9(tap1b, 0x7a) + m9(tap2a, 0x7b));

			s32 tap2b = m7(tap1c, 0x7c) + m7(tap2a, 0x7d);

			s32 tap1d = bvar.r(0x9c);
			s32 tap1e = bvar.r(0x9f);

			bvar.w(0xa8, m9(m_var_h1, 0xa5) + m9(tap1d, 0xa6) + m9(tap2b, 0xa7));
			m_var_h1 = tap1d;

			bvar.w(0xae, m9(m_var_h2, 0xa8) + m9(tap1e, 0xa9) + m9(tap2b, 0xaa));
			m_var_h2 = tap1e;

			s32 tap1f = bvar.r(0xab);
			s32 tap1g = bvar.r(0xb1);

			bvar.w(0xb7, m9(m_var_h3, 0xb3) + m9(tap1f, 0xb4) + m9(tap2b, 0xb5));
			m_var_h3 = tap1f;

			bvar.w(0xba, m9(m_var_h4, 0xb6) + m9(tap1g, 0xb7) + m9(tap2b, 0xb8));
			m_var_h4 = tap1g;

			s32 tap1h = bvar.r(0x7e);

			s32 tap3a = m9(bvar.r(0x81) + bvar.r(0x84) + bvar.r(0x87) + bvar.r(0x8a), 0x8f) + m9(tap1h, 0x93);
			s32 tap3b = bvar.r(0xa5);
			bvar.w(0xb4, m9(tap3b, 0xaf) + m9(tap3a, 0xb0));
			s32 var_o_l = m7(tap3b, 0xb1) + m7(tap3a, 0xb2);

			s32 tap4a = m9(bvar.r(0x8d) + bvar.r(0x90) + bvar.r(0x93) + bvar.r(0x96), 0x9c) + m9(tap1h, 0xa0);
			s32 tap4b = bvar.r(0x99);
			bvar.w(0xa2, m9(tap4b, 0xa1) + m9(tap4a, 0xa2));
			s32 var_o_r = m7(tap4b, 0xa3) + m7(tap4a, 0xa4);

			//   auto-wah effect with lfo
			// Two stages of filtering
			s32 var_filter_l_2 = m7(m_var_filter_l_1, 0x80) + m7(var_l, 0x81)          + m9(m_var_filter_l_2, 0x82);
			s32 var_filtered_l = m7(m_var_filter_l_2, 0x83) + m7(var_filter_l_2, 0x84) + m9(m_var_filter_l_3, 0x85);

			m_var_filter_l_1 = var_l;
			m_var_filter_l_2 = var_filter_l_2;
			m_var_filter_l_3 = var_filtered_l;
			s32 var_filter_r_2 = m7(m_var_filter_r_1, 0x6f) + m7(var_r, 0x70)          + m9(m_var_filter_r_2, 0x71);
			s32 var_filtered_r = m7(m_var_filter_r_2, 0x72) + m7(var_filter_r_2, 0x73) + m9(m_var_filter_r_3, 0x74);

			m_var_filter_r_1 = var_r;
			m_var_filter_r_2 = var_filter_r_2;
			m_var_filter_r_3 = var_filtered_r;

			// Mixing
			s32 var_w_l = m7(var_filtered_l, 0x94) + m7(var_filtered_r, 0x95);
			s32 var_w_r = m7(var_filtered_r, 0x88);

			// Amplitude LFO and filtering
			lfo_step(m_var_lfo_phase, 0x7e);
			s32 amp = alfo(m_var_lfo_phase, 0, 0x86, 0x87, true);

			m_var_filterp_l_1 = m9v(m9(m_var_filterp_l_1, 0x89) + m9(m_var_filterp_l_2, 0x8a) + var_w_l, amp) + m9(m_var_filterp_l_1, 0x8b);
			m_var_filterp_l_2 = m9v(m_var_filterp_l_1, amp) + m9(m_var_filterp_l_2, 0x8d);

			m_var_filterp_r_1 = m9v(m9(m_var_filterp_r_1, 0x96) + m9(m_var_filterp_r_2, 0x97) + var_w_r, amp) + m9(m_var_filterp_r_1, 0x98);
			m_var_filterp_r_2 = m9v(m_var_filterp_r_1, amp) + m9(m_var_filterp_r_2, 0x9a);

			var_out_l = m9(var_filtered_l, 0xb9) +                   m9(m_var_filterp_l_1, 0xba) + m9(var_o_l, 0xbb);
			var_out_r = m9(var_filtered_r, 0xab) + m9(var_r, 0xac) + m9(m_var_filterp_r_1, 0xad) + m9(var_o_r, 0xae);
			break;
		}
		}


		// Chorus block
		//   Update the output volume
		m_cho_vol = m9(m_cho_vol, 0x58) + m_const[0x57];

		//   Scale the input
		cho_l = m7(cho_l, 0x02);
		cho_r = m7(cho_r, 0x05);

		// Add in the other channels
		cho_l += m9v(m7(var_out_l, 0x03), m_var_vol);
		cho_r += m9v(m7(var_out_r, 0x06), m_var_vol);

		//   A LFO with (up to) three phases to pick up the reverb
		lfo_step(m_cho_lfo_phase, 0x09);

		s32 cho_lfo_1 = bcho.rlfo(0x1b, m_cho_lfo_phase, 0,             0x1a);
		s32 cho_lfo_2 = bcho.rlfo(0x2a, m_cho_lfo_phase, m_const[0x25], 0x28);
		s32 cho_lfo_3 = bcho.rlfo(0x39, m_cho_lfo_phase, m_const[0x34], 0x37);

		//   Two stages of filtering
		s32 cho_filter_r_2 = m7(m_cho_filter_r_1, 0x3c) + m7(cho_r, 0x3d)          + m9(m_cho_filter_r_2, 0x3e);
		s32 cho_filtered_r = m7(m_cho_filter_r_2, 0x3f) + m7(cho_filter_r_2, 0x40) + m9(m_cho_filter_r_3, 0x41);

		m_cho_filter_r_1 = cho_r;
		m_cho_filter_r_2 = cho_filter_r_2;
		m_cho_filter_r_3 = cho_filtered_r;

		s32 cho_filter_l_2 = m7(m_cho_filter_l_1, 0x49) + m7(cho_l, 0x4a)          + m9(m_cho_filter_l_2, 0x4b);
		s32 cho_filtered_l = m7(m_cho_filter_l_2, 0x4c) + m7(cho_filter_l_2, 0x4d) + m9(m_cho_filter_l_3, 0x4e);

		m_cho_filter_l_1 = cho_l;
		m_cho_filter_l_2 = cho_filter_l_2;
		m_cho_filter_l_3 = cho_filtered_l;

		//   Reverb feedback from there, slighly assymetric to cover more possibilities
		bcho.w(0x42, m9(cho_lfo_2, 0x42) + cho_filtered_r);
		bcho.w(0x51, m9(cho_lfo_1, 0x4f) + cho_filtered_l + m9(cho_filtered_r, 0x50));

		//   Final value by combining the LFO-ed reverbs
		s32 cho_out_l = m9(cho_lfo_1, 0x60) + m9(cho_lfo_3, 0x61);
		s32 cho_out_r = m9(cho_lfo_2, 0x69) + m9(cho_lfo_3, 0x6a);



		// Reverb block
		//   Update the output volume
		m_rev_vol = m9(m_rev_vol, 0x0c) + m_const[0x0b];

		//   Scale the input
		rev = m7(rev, 0x11);

		//   Add in the other channels
		rev += m9v(m7(cho_out_l, 0x12) + m7(cho_out_r, 0x13), m_cho_vol);
		rev += m9v(m7(var_out_l, 0x14) + m7(var_out_r, 0x15), m_var_vol);

		//   Two stages of filtering (hpf then lpf)
		s32 rev_filter_2 = m7(m_rev_filter_1, 0x2d) + m7(rev, 0x2e)          + m9(m_rev_filter_2, 0x2f);
		s32 rev_filtered = m7(m_rev_filter_2, 0x30) + m7(rev_filter_2, 0x31) + m9(m_rev_filter_3, 0x32);

		m_rev_filter_1 = rev;
		m_rev_filter_2 = rev_filter_2;
		m_rev_filter_3 = rev_filtered;

		//   Main reverb
		brev.w(0x30, m9(brev.r(0x21), 0x29) + m9(brev.r(0x18), 0x2a));
		brev.w(0x33, m9(brev.r(0x1b), 0x33) + rev_filtered);

		//   Second dual reverb
		s32 rev_1 = m7(brev.r(0x33), 0x2b) + m7(brev.r(0x18), 0x2c);
		s32 rev_2 = m7(brev.r(0x27), 0x3a) + m7(rev_1, 0x3b);
		brev.w(0x3f, m9(brev.r(0x39), 0x38) + m9(rev_1, 0x39));

		//   Four more parallel layers with filtering
		brev.w(0x5d, m9(m_rev_hist_a, 0x59) + m9(brev.r(0x24), 0x5a) + m9(rev_2, 0x5b));
		m_rev_hist_a = brev.r(0x24);
		brev.w(0x63, m9(m_rev_hist_b, 0x5c) + m9(brev.r(0x54), 0x5d) + m9(rev_2, 0x5e));
		m_rev_hist_b = brev.r(0x54);
		brev.w(0x69, m9(m_rev_hist_c, 0x62) + m9(brev.r(0x5a), 0x63) + m9(rev_2, 0x64));
		m_rev_hist_c = brev.r(0x63);
		brev.w(0x6c, m9(m_rev_hist_d, 0x65) + m9(brev.r(0x60), 0x66) + m9(rev_2, 0x67));
		m_rev_hist_d = brev.r(0x66);

		//   Split final pick-up and injection
		s32 rev_base_l = m9(brev.r(0x00) + brev.r(0x03) + brev.r(0x06) + brev.r(0x09), 0x1c) + m9(brev.r(0xbd), 0x1b);
		brev.w(0x48, m9(brev.r(0x36), 0x45) + m9(rev_base_l, 0x46));
		s32 rev_out_l = m7(brev.r(0x36), 0x47) + m7(rev_base_l, 0x48);

		s32 rev_base_r = m9(brev.r(0x0c) + brev.r(0x0f) + brev.r(0x12) + brev.r(0x15), 0x21) + m9(brev.r(0xbd), 0x20);
		brev.w(0x48, m9(brev.r(0x36), 0x51) + m9(rev_base_r, 0x52));
		s32 rev_out_r = m7(brev.r(0x36), 0x53) + m7(rev_base_r, 0x54);

		// Scale the dry input
		dry_l = m7(dry_l, 0xbe);
		dry_r = m7(dry_r, 0x01);

		// Add in the other channels
		dry_l += m9v(rev_out_l, m_rev_vol) + m9v(m9(cho_out_l, 0x17), m_cho_vol) + m9v(m9(var_out_l, 0x18), m_var_vol);
		dry_r += m9v(rev_out_r, m_rev_vol) + m9v(m9(cho_out_r, 0x0e), m_cho_vol) + m9v(m9(var_out_r, 0x0f), m_var_vol);

		// Match MAME's 18-bit ADC clamp after its six-bit output shift.
		const auto left18 = std::clamp<s32>(arithmetic_shift_right(dry_l, 6U), -0x20000, 0x1ffff);
		const auto right18 = std::clamp<s32>(arithmetic_shift_right(dry_r, 6U), -0x20000, 0x1ffff);
		m_buffer_offset--;
		m_sample_counter++;
		return {static_cast<s32>(left18 * 64), static_cast<s32>(right18 * 64)};
    }

} // namespace qs300
