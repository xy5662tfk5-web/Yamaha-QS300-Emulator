#include "qs300/swp00_h8_meg_factory_voice_applier.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

bool Swp00H8MegFactoryVoiceApplier::load_normalized_subcpu(
    const std::vector<std::uint8_t>& normalized_subcpu, std::string& error) {
    clear();
    if (!m_transforms.load_normalized_subcpu(normalized_subcpu,error)) {
        clear();
        return false;
    }
    if (!m_writer.load_normalized_subcpu(normalized_subcpu,error)) {
        clear();
        return false;
    }
    constexpr std::size_t kFamilyCDefaultsBytes=40U;
    if (normalized_subcpu.size() != Swp00H8MegRegisterWriter::kSubCpuRomBytes ||
        kPowerOnFamilyCDefaultsAddress + kFamilyCDefaultsBytes > normalized_subcpu.size()) {
        clear();
        error="QS300 H8 Family-C power-on defaults are outside SubCPU ROM";
        return false;
    }
    // H8 0x10DC2 copies the 40-byte block at 0x702B8 to RAM 0x611C28.
    // Later 0x1793A copies 0x611C4D -> 0x6002C0 (E0), while 0x163B2
    // copies 0x611C42 -> 0x6002D6.
    m_power_on_runtime_state.input_e0 =
        normalized_subcpu[kPowerOnFamilyCDefaultsAddress+kPowerOnInputE0Offset];
    m_power_on_runtime_state.state_6002d6 =
        normalized_subcpu[kPowerOnFamilyCDefaultsAddress+kPowerOnState6002d6Offset];
    m_power_on_runtime_state.update_guard_600043=0U;
    m_power_on_runtime_state.update_state_600349=0U;
    m_ready=true;
    return true;
}

void Swp00H8MegFactoryVoiceApplier::clear() noexcept {
    m_ready=false;
    m_power_on_runtime_state={};
    m_transforms.clear();
    m_writer.clear();
}

bool Swp00H8MegFactoryVoiceApplier::apply_family_c_selector1_default_pair(
    std::uint8_t family_c_mode,std::uint8_t family_c_selector,
    Swp00MegRegisterFile& registers,
    Swp00H8MegFactoryVoiceApplyResult& result,
    std::string& error) const noexcept {
    result={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 factory Voice applier is not loaded from SubCPU ROM";
        return false;
    }
    // The group-2 jump-table entry for selector 1 routes to H8 0x254E0.
    if(family_c_mode!=0U || family_c_selector!=1U)
        return true;

    std::int16_t converted=0;
    if(!m_transforms.scale_family_c(family_c_mode,family_c_selector,
                                    0x0200U,converted,error))
        return false;

    std::array<std::uint8_t,
        Swp00H8MegParameterTransforms::kParameter10RegisterIndexCount> parameter_map{};
    if(!m_transforms.parameter10_wet_dry_register_indices(parameter_map,error))
        return false;

    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> shadow{};
    for(std::size_t i=0;i<shadow.size();++i) {
        if(!registers.read_constant_word(i,shadow[i])) {
            error="QS300 Family-C selector-1 default writer could not read the base constant bank";
            return false;
        }
    }
    // H8 0x255D8 writes 730A7 first and 730A4 second.
    const std::array<std::uint8_t,2U> index_map{{
        parameter_map[3U],parameter_map[0U]
    }};
    shadow[index_map[0]]=static_cast<std::uint16_t>(converted);
    shadow[index_map[1]]=static_cast<std::uint16_t>(converted);

    Swp00H8MegRegisterWriteResult write_result{};
    if(!m_writer.write_constant_batch(index_map.data(),index_map.size(),
        shadow,0U,registers,write_result,error))
        return false;
    result.handled=true;
    result.constant_words_written=write_result.words_written;
    result.skipped_by_guard=write_result.skipped_by_update_guard;
    return true;
}

bool Swp00H8MegFactoryVoiceApplier::apply_parameter9(
    const FactoryNormalVoice& voice,
    std::uint8_t family_c_mode, std::uint8_t family_c_selector,
    const Swp00H8MegFactoryVoiceRuntimeState& runtime,
    Swp00MegRegisterFile& registers,
    Swp00H8MegFactoryVoiceApplyResult& result,
    std::string& error) const noexcept {
    result={};
    error.clear();
    if (!m_ready) {
        error="QS300 H8 factory Voice applier is not loaded from SubCPU ROM";
        return false;
    }

    // The 22-entry mode-0 jump table at 0x72CC2 routes only selectors
    // 2..7 and 20..21 through 0x22DFE. All other selectors use other H8
    // handlers (including selector 1 -> 0x254E0) and must not be modified here.
    if (family_c_mode != 0U ||
        !((family_c_selector >= 2U && family_c_selector <= 7U) ||
          family_c_selector == 20U || family_c_selector == 21U))
        return true;

    Swp00H8MegCommonParameterRange range{};
    if (!m_transforms.common_parameter_range(
            family_c_mode,family_c_selector,9U,range,error))
        return false;

    // The 0x6EEFA wet/dry lookup has 129 entries and the H8 path indexes
    // it with 0x80-parameter. Selector records whose clamp domain extends
    // outside [0,128] belong to a different handler path; do not guess.
    if (range.lower < 0 || range.upper > 0x80)
        return true;

    const auto raw=static_cast<std::int32_t>(voice.common_raw[0x1FU]);
    const auto normalized=std::clamp<std::int32_t>(
        raw,static_cast<std::int32_t>(range.lower),
        static_cast<std::int32_t>(range.upper));
    const auto parameter=static_cast<std::uint8_t>(normalized);

    std::array<Swp00H8MegConstantValue,
        Swp00H8MegParameterTransforms::kFamilyC22DfeParameter9PrimaryWriteCount> primary{};
    if (!m_transforms.family_c_22dfe_parameter9_primary_values(
            parameter,primary,error))
        return false;

    std::array<Swp00H8MegConstantValue,
        Swp00H8MegParameterTransforms::kFamilyC22DfeParameter9SecondaryWriteCount> secondary{};
    std::size_t secondary_count=0U;
    if (!m_transforms.family_c_22dfe_parameter9_secondary_values(
            parameter,runtime.input_e0,runtime.state_6002d6,
            family_c_mode,family_c_selector,secondary,secondary_count,error))
        return false;

    std::array<std::uint16_t,Swp00MegRegisterFile::kConstantRegisterCount> shadow{};
    for (std::size_t i=0;i<shadow.size();++i) {
        if (!registers.read_constant_word(i,shadow[i])) {
            error="QS300 H8 factory Voice applier could not read the base constant bank";
            return false;
        }
    }
    for (const auto& value:primary)
        shadow[value.constant_index]=value.value;
    for (std::size_t i=0;i<secondary_count;++i)
        shadow[secondary[i].constant_index]=secondary[i].value;

    std::array<std::uint8_t,Swp00H8MegParameterTransforms::kParameter10RegisterIndexCount> index_map{};
    if (!m_transforms.parameter10_wet_dry_register_indices(index_map,error))
        return false;

    Swp00H8MegRegisterWriteResult write_result{};
    if (!m_writer.write_conditional_constant_batch(
            index_map.data(),index_map.size(),shadow,
            runtime.update_guard_600043,runtime.update_state_600349,
            registers,write_result,error))
        return false;

    result.handled=true;
    result.skipped_by_guard=write_result.skipped_by_update_guard;
    result.normalized_parameter9=parameter;
    result.constant_words_written=write_result.words_written;
    return true;
}

} // namespace qs300
