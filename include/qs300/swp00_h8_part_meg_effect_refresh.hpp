#pragma once

#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_meg_register_file.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// Inputs to the original H8 routines 0x17CC6, 0x17B28 and 0x17B96.
// They are named after their actual RAM shadows; no Yamaha-level meaning
// is assigned to the selector bytes until the corresponding Voice/Part
// update dispatcher has supplied them.
struct Swp00H8PartMegEffectInputs {
    std::uint8_t reverb_scale_60034D{};       // active PartState +0x0F; runtime context mirror +0x13
    std::uint8_t chorus_scale_60034E{};       // active PartState +0x10; runtime context mirror +0x12
    std::uint8_t parameter_60034F{};          // runtime PartState +0x0E; zero defaults to 0x40
    std::uint8_t selector_60034B{};            // H8 runtime selector
    std::uint8_t selector_60034C{};            // H8 runtime selector
    std::uint8_t global_selector_60FDBA{};     // H8 runtime selector
    std::uint8_t chorus_state_600373{};        // 0 enables the +0x10 ROM offset
    std::uint8_t update_busy_600344{};         // non-zero suppresses these updates
};

struct Swp00H8PartMegEffectShadow {
    bool updated{};
    std::uint8_t reverb_scale_60034D{};
    std::uint8_t chorus_scale_60034E{};
    std::uint8_t parameter_60034F{};
    std::uint16_t base_600032{};
    std::uint16_t base_600034{};
    std::uint16_t coefficient_600006{};
    std::uint16_t coefficient_600008{};
    std::uint16_t reverb_60000A{};
    std::uint16_t reverb_60000C{};
    std::uint16_t chorus_60000E{};
    std::uint16_t chorus_600010{};
    std::uint16_t reverb_mirror_600026{};
    std::uint16_t reverb_mirror_600028{};
    std::uint16_t chorus_mirror_60002A{};
    std::uint16_t chorus_mirror_60002C{};
};

// Result of transferring the H8 RAM effect coefficients into the modeled
// byte-addressed SWP00 MEG constant-register window.
struct Swp00H8PartMegEffectRegisterWriteResult {
    std::size_t words_written{};
    bool skipped_not_updated{};
};

class Swp00H8PartMegEffectRefresh final {
public:
    static constexpr std::size_t kRomBytes=0x80000U;
    static constexpr std::size_t kWetCurveAddress=0x2E582U;
    static constexpr std::size_t kCoefficientCurveAddress=0x7046EU;
    static constexpr std::size_t kSelectorCurveAddress=0x705EEU;
    static constexpr std::size_t kParameterCurveAddress=0x7056EU;
    static constexpr std::size_t kWetCurveBytes=128U;
    static constexpr std::size_t kCoefficientCurveWords=128U;
    static constexpr std::size_t kSelectorCurveBytes=128U;
    static constexpr std::size_t kParameterCurveBytes=129U;

    bool load(const FirmwareRomSet& firmware,std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    // H8 0x17CC6: refreshes base words 0x600032/34, parameter coefficients
    // 0x600006/08 and the Reverb/Chorus coefficient pairs. This entry point
    // has no internal 0x600344 busy check; caller-side setters own its gate.
    bool refresh_all(const Swp00H8PartMegEffectInputs& input,
                     Swp00H8PartMegEffectShadow& output,
                     std::string& error) const noexcept;

    // H8 0x17B28 and 0x17B96: update only the matching wet block using the
    // already calculated base words in the caller's RAM shadow.
    bool refresh_reverb(const Swp00H8PartMegEffectInputs& input,
                        Swp00H8PartMegEffectShadow& in_out,
                        std::string& error) const noexcept;
    bool refresh_chorus(const Swp00H8PartMegEffectInputs& input,
                        Swp00H8PartMegEffectShadow& in_out,
                        std::string& error) const noexcept;

    // H8 single-word MEG transfers recovered in the Part-MEG refresh path:
    // 600006 -> 0x230, 600008 -> 0x21E, 60000A -> 0x228,
    // 60000C -> 0x22A, 60000E -> 0x206, 600010 -> 0x20C.
    // The *_registers variants mirror the H8 routine granularity: a full
    // refresh writes six words; Reverb/Chorus refreshes write only their pair.
    bool write_all_registers(
        const Swp00H8PartMegEffectShadow& shadow,
        Swp00MegRegisterFile& registers,
        Swp00H8PartMegEffectRegisterWriteResult& result,
        std::string& error) const noexcept;
    bool write_reverb_registers(
        const Swp00H8PartMegEffectShadow& shadow,
        Swp00MegRegisterFile& registers,
        Swp00H8PartMegEffectRegisterWriteResult& result,
        std::string& error) const noexcept;
    bool write_chorus_registers(
        const Swp00H8PartMegEffectShadow& shadow,
        Swp00MegRegisterFile& registers,
        Swp00H8PartMegEffectRegisterWriteResult& result,
        std::string& error) const noexcept;

private:
    bool m_ready{};
    std::array<std::uint8_t,kWetCurveBytes> m_wet_curve{};
    std::array<std::uint16_t,kCoefficientCurveWords> m_coefficient_curve{};
    std::array<std::uint8_t,kSelectorCurveBytes> m_selector_curve{};
    std::array<std::uint8_t,kParameterCurveBytes> m_parameter_curve{};

    std::uint16_t coefficient(std::uint16_t index) const noexcept;
    static std::uint16_t add_word(std::uint16_t left,std::uint16_t right) noexcept;
};

} // namespace qs300
