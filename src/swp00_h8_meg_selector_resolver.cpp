#include "qs300/swp00_h8_meg_selector_resolver.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace qs300 {
namespace {
bool range_ok(std::size_t size,std::size_t address,std::size_t length) noexcept {
    return address<=size && length<=size-address;
}
}

bool Swp00H8MegSelectorResolver::load(
    const FirmwareRomSet& firmware,std::string& error) {
    if(!firmware.ready()) {
        clear();
        error="QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}

bool Swp00H8MegSelectorResolver::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,std::string& error) {
    clear();
    error.clear();
    if(rom.size()!=kRomBytes) {
        error="Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    if(!range_ok(rom.size(),kFamilyALowMap,50U)||
       !range_ok(rom.size(),kFamilyAHighMap,40U)||
       !range_ok(rom.size(),kFamilyBTypeMap,30U)||
       !range_ok(rom.size(),kFamilyCTypeMap,150U)||
       !range_ok(rom.size(),kFamilyCModeMap,150U)||
       !range_ok(rom.size(),kFamilyCSpecialSelectorMap,10U)||
       !range_ok(rom.size(),kFamilyCSpecialModeMap,10U)) {
        error="QS300 H8 MEG selector lookup table is outside SubCPU ROM";
        return false;
    }
    const auto max_value=[](const std::vector<std::uint8_t>& bytes,
                            std::size_t address,std::size_t count) {
        return *std::max_element(bytes.begin()+static_cast<std::ptrdiff_t>(address),
                                 bytes.begin()+static_cast<std::ptrdiff_t>(address+count));
    };
    if(max_value(rom,kFamilyALowMap,50U)>8U||
       max_value(rom,kFamilyAHighMap,40U)>12U||
       max_value(rom,kFamilyBTypeMap,30U)>14U||
       max_value(rom,kFamilyCTypeMap,150U)>22U||
       max_value(rom,kFamilyCModeMap,150U)>3U||
       max_value(rom,kFamilyCSpecialSelectorMap,10U)>12U||
       max_value(rom,kFamilyCSpecialModeMap,10U)>3U) {
        error="QS300 H8 MEG selector ROM table contains an invalid output value";
        return false;
    }
    m_sub_cpu=rom;
    m_ready=true;
    return true;
}

void Swp00H8MegSelectorResolver::clear() noexcept {
    m_ready=false;
    m_sub_cpu.clear();
}

bool Swp00H8MegSelectorResolver::resolve(
    const Swp00H8MegSelectorInputs& input,
    Swp00MegRuntimeSelectors& selectors,
    std::string& error) const noexcept {
    selectors={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 MEG selector tables are not loaded";
        return false;
    }

    // H8 0x15FD6..0x16086: index >= 10 is replaced by zero.
    auto a_index=input.family_a_index;
    if(a_index>=10U) a_index=0U;
    if(input.family_a_type<=4U) {
        const auto address=kFamilyALowMap+
            static_cast<std::size_t>(input.family_a_type)*10U+a_index;
        selectors.family_a=m_sub_cpu[address];
    } else if(input.family_a_type>=0x10U &&
              input.family_a_type<=0x13U && input.family_a_type!=0x12U) {
        const auto address=kFamilyAHighMap+
            static_cast<std::size_t>(input.family_a_type-0x10U)*10U+a_index;
        selectors.family_a=m_sub_cpu[address];
    }

    // H8 0x16090..0x1610A: only B types 0x41..0x43 select a table row.
    auto b_index=input.family_b_index;
    if(b_index>=10U) b_index=0U;
    if(input.family_b_type>=0x41U && input.family_b_type<=0x43U) {
        const auto address=kFamilyBTypeMap+
            static_cast<std::size_t>(input.family_b_type-0x41U)*10U+b_index;
        selectors.family_b=m_sub_cpu[address];
    }

    // H8 0x1610E..0x1626E: C type ranges choose selector and C mode.
    auto c_index=input.family_c_index;
    if(c_index>=10U) c_index=0U;
    if(input.family_c_type>0x4EU) {
        selectors.family_c=1U;
        selectors.family_c_mode=0U;
    } else if(input.family_c_type>=0x40U) {
        const auto row=static_cast<std::size_t>(input.family_c_type-0x40U)*10U;
        selectors.family_c=m_sub_cpu[kFamilyCTypeMap+row+c_index];
        selectors.family_c_mode=m_sub_cpu[kFamilyCModeMap+row+c_index];
    } else if(input.family_c_type==0x14U) {
        selectors.family_c=m_sub_cpu[kFamilyCSpecialSelectorMap+c_index];
        selectors.family_c_mode=m_sub_cpu[kFamilyCSpecialModeMap+c_index];
    } else if(input.family_c_type<=0x0BU) {
        selectors.family_c=((input.mode_flags_6002d6&1U)!=0U)?0U:1U;
        selectors.family_c_mode=0U;
    } else {
        // Types 0x0C..0x13 and 0x15..0x3F leave the existing RAM bytes intact.
        selectors.family_c=input.current_family_c_selector;
        selectors.family_c_mode=input.current_family_c_mode;
    }

    if(selectors.family_a>=13U||selectors.family_b>=15U||
       selectors.family_c>=23U||selectors.family_c_mode>3U) {
        error="QS300 H8 MEG selector result exceeds its downstream 190F6 lookup range";
        selectors={};
        return false;
    }
    selectors.meg_control_600042=input.meg_control_600042;
    return true;
}


bool Swp00H8MegSelectorResolver::resolve_power_on_defaults(
    std::uint8_t global_mode,
    Swp00MegRuntimeSelectors& selectors,
    std::string& error) const noexcept {
    selectors = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG selector tables are not loaded";
        return false;
    }

    // H8 0x10DC2..0x10E24:
    //   0x7028E (20 bytes) -> 0x611BFE
    //   0x702E0 (mode 0) or 0x702A2 (other modes), 22 bytes -> 0x611C12
    //   0x702B8 (40 bytes) -> 0x611C28
    constexpr std::size_t kFamilyADefaults = 0x7028EU;
    constexpr std::size_t kFamilyBMode0Defaults = 0x702E0U;
    constexpr std::size_t kFamilyBOtherModeDefaults = 0x702A2U;
    constexpr std::size_t kFamilyCDefaults = 0x702B8U;
    const auto family_b_defaults = global_mode == 0U
        ? kFamilyBMode0Defaults : kFamilyBOtherModeDefaults;
    if (!range_ok(m_sub_cpu.size(), kFamilyADefaults, 20U) ||
        !range_ok(m_sub_cpu.size(), family_b_defaults, 22U) ||
        !range_ok(m_sub_cpu.size(), kFamilyCDefaults, 40U)) {
        error = "QS300 H8 power-on MEG selector initializer is outside SubCPU ROM";
        return false;
    }

    Swp00H8MegSelectorInputs input{};
    input.family_a_type = m_sub_cpu[kFamilyADefaults];
    input.family_a_index = m_sub_cpu[kFamilyADefaults + 1U];
    input.family_b_type = m_sub_cpu[family_b_defaults];
    input.family_b_index = m_sub_cpu[family_b_defaults + 1U];
    input.family_c_type = m_sub_cpu[kFamilyCDefaults];
    input.family_c_index = m_sub_cpu[kFamilyCDefaults + 1U];

    // 0x163B2 copies five bytes beginning at 0x611C3E into
    // 0x6002D0/CE/D2/D4/D6. C+0x1A is therefore the 0x6002D6 flag.
    input.mode_flags_6002d6 = m_sub_cpu[kFamilyCDefaults + 0x1AU];

    // H8 0x15F00 temporarily sets 0x600042 to one, then resets it to zero
    // and calls 0x27F7A to apply the final power-on MEG control byte.
    input.meg_control_600042 = 0U;
    return resolve(input, selectors, error);
}

} // namespace qs300
