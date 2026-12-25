#pragma once

#include "qs300/swp00_meg_register_file.hpp"
#include "qs300/swp00_voice_blocks.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace qs300 {

struct Swp00MegOutput {
    std::int32_t left{};
    std::int32_t right{};
};

// Port of the SWP00 MEG post-AWM2 effects path from MAME's BSD-3-Clause
// SWP00 implementation. It consumes the seven per-device AWM2 buses and the
// 64 offset / 192 constant words programmed by the SubCPU firmware.
class Swp00MegProcessor final {
public:
    Swp00MegProcessor() noexcept = default;

    void reset() noexcept;
    bool load_registers(const Swp00MegRegisterFile& registers) noexcept;
    // Replaces the programmed words without clearing delay lines, LFO phases,
    // or filter histories. Intended for live H8 parameter/PartState refreshes.
    bool update_registers(const Swp00MegRegisterFile& registers) noexcept;
    bool configured() const noexcept { return m_configured; }
    std::uint8_t control() const noexcept { return m_meg_control; }

    // Input buses are sums of all active AWM2 channels for one output sample.
    // Returned values are pre-DAC accumulators (same scale as AWM2 dry buses).
    Swp00MegOutput process(const Swp00ChannelBus& input) noexcept;

private:
    using s32 = std::int32_t;
    using s64 = std::int64_t;
    using u32 = std::uint32_t;
    using u64 = std::uint64_t;

    template <std::size_t Size>
    class DelayBlock final {
    public:
        DelayBlock(Swp00MegProcessor* owner, std::array<s32, Size>& buffer) noexcept
            : m_owner(owner), m_buffer(buffer) {}
        s32 r(int offreg) const noexcept;
        void w(int offreg, s32 value) const noexcept;
        s32 rlfo(int offreg, u32 phase, s32 delta_phase, int levelreg) const noexcept;
        s32 rlfo2(int offreg, s32 offset) const noexcept;
    private:
        Swp00MegProcessor* m_owner;
        std::array<s32, Size>& m_buffer;
    };

    std::array<s32, 0x20000> m_rev_buffer{};
    std::array<s32, 0x8000> m_cho_buffer{};
    std::array<s32, 0x20000> m_var_buffer{};

    std::array<std::uint16_t, 0x40> m_offset{};
    std::array<std::uint16_t, 0xC0> m_const{};
    u32 m_sample_counter{};
    u32 m_buffer_offset{};
    std::uint8_t m_meg_control{};
    bool m_configured{};

    s32 m_rev_vol{}, m_cho_vol{}, m_var_vol{};

    u32 m_var_lfo_phase{};
    s32 m_var_lfo_h_1{}, m_var_lfo_h_2{};
    s32 m_var_lfo1a{}, m_var_lfo2a{}, m_var_lfo3a{}, m_var_lfo4a{};

    s32 m_var_filter_1{}, m_var_filter_2{}, m_var_filter_3{};
    s32 m_var_filter_l_1{}, m_var_filter_l_2{}, m_var_filter_l_3{};
    s32 m_var_filter_r_1{}, m_var_filter_r_2{}, m_var_filter_r_3{};
    s32 m_var_filter2_1{}, m_var_filter2_2a{}, m_var_filter2_2b{};
    s32 m_var_filter2_3a{}, m_var_filter2_3b{}, m_var_filter2_4{};
    s32 m_var_filter3_1{}, m_var_filter3_2{};

    s32 m_var_filterp_l_1{}, m_var_filterp_l_2{}, m_var_filterp_l_3{};
    s32 m_var_filterp_l_4{}, m_var_filterp_l_5{}, m_var_filterp_l_6{};
    s32 m_var_filterp_r_1{}, m_var_filterp_r_2{}, m_var_filterp_r_3{};
    s32 m_var_filterp_r_4{}, m_var_filterp_r_5{}, m_var_filterp_r_6{};

    s32 m_var_h1{}, m_var_h2{}, m_var_h3{}, m_var_h4{};

    u32 m_cho_lfo_phase{};
    s32 m_cho_filter_l_1{}, m_cho_filter_l_2{}, m_cho_filter_l_3{};
    s32 m_cho_filter_r_1{}, m_cho_filter_r_2{}, m_cho_filter_r_3{};

    s32 m_rev_filter_1{}, m_rev_filter_2{}, m_rev_filter_3{};
    s32 m_rev_hist_a{}, m_rev_hist_b{}, m_rev_hist_c{}, m_rev_hist_d{};

    static s32 arithmetic_shift_right(s64 value, unsigned bits) noexcept;
    s32 rext(int reg) const noexcept;
    static s32 m7v(s32 value, s32 mult) noexcept;
    s32 m7(s32 value, int reg) const noexcept;
    static s32 m9v(s32 value, s32 mult) noexcept;
    s32 m9(s32 value, int reg) const noexcept;

    s32 lfo_get_step(int reg) const noexcept;
    void lfo_step(u32& phase, int reg) const noexcept;
    static s32 lfo_saturate(s32 phase) noexcept;
    static u32 lfo_wrap(s32 phase, s32 delta_phase) noexcept;
    void filtered_lfo_step(s32& position, s32 phase, int delta_reg,
                           int post_delta_reg, int scale_reg,
                           int feedback_reg) const noexcept;
    s32 alfo(u32 phase, s32 delta_phase, int level_reg,
             int offset_reg, bool subtract) const noexcept;
    s32 lfo_mod(s32 phase, int scale_reg) const noexcept;
    s32 lfo_scale(s32 phase, int scale_reg) const noexcept;
    s32 lfo_wrap_reg(s32 phase, int delta_reg) const noexcept;
    s32 saturate(s32 value) const noexcept;
};

} // namespace qs300
