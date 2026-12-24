#include "qs300/swp00_h8_voice_common_meg.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
namespace qs300 {
namespace {
std::uint16_t read_be16(const std::array<std::uint8_t,
    Swp00H8VoiceCommonMegCommandBuilder::kCommonBytes>& bytes,
    std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(bytes[offset])<<8U) |
        static_cast<std::uint16_t>(bytes[offset+1U]));
}
}
bool Swp00H8VoiceCommonMegCommandBuilder::build(
    const FactoryNormalVoice& voice,
    std::array<Swp00VoiceCommonMegCommand,kCommandCount>& commands,
    std::string& error) const {
    return build(voice.common_raw,commands,error);
}
bool Swp00H8VoiceCommonMegCommandBuilder::build(
    const std::array<std::uint8_t,kCommonBytes>& common,
    std::array<Swp00VoiceCommonMegCommand,kCommandCount>& commands,
    std::string& error) const {
    commands={}; error.clear();
    commands[0]={0x0FU,1U,common[0x0FU],0x60034DU,0x6002D2U,7U,3U,
        Swp00VoiceCommonMegTransform::DirectByte,0xFFU};
    commands[1]={0x10U,1U,common[0x10U],0x60034EU,0x6002D4U,8U,3U,
        Swp00VoiceCommonMegTransform::DirectByte,0xFFU};
    commands[2]={0x11U,1U,common[0x11U],0x6002CCU,0U,4U,3U,
        Swp00VoiceCommonMegTransform::DirectByte,0xFFU};
    constexpr std::array<std::uint8_t,5> offsets{{0x14U,0x16U,0x18U,0x1AU,0x1CU}};
    constexpr std::array<std::uint32_t,5> staging{{
        0x6002A4U,0x6002A6U,0x6002A8U,0x6002AAU,0x6002ACU}};
    for(std::size_t i=0;i<offsets.size();++i) {
        const auto offset=static_cast<std::size_t>(offsets[i]);
        commands[3U+i]={offsets[i],2U,read_be16(common,offset),staging[i],0U,
            static_cast<std::uint8_t>(i),2U,
            Swp00VoiceCommonMegTransform::H8RangeClampThenDispatch,
            static_cast<std::uint8_t>(i)};
    }
    commands[8]={0x1FU,1U,common[0x1FU],0x6002B6U,0U,9U,2U,
        Swp00VoiceCommonMegTransform::H8RangeClampThenDispatch,9U};
    for(const auto& command:commands) {
        if(command.parameter_group!=2U && command.parameter_group!=3U) {
            error="QS300 Voice Common MEG command has an unsupported H8 parameter group";
            commands={}; return false;
        }
        if(command.transform==Swp00VoiceCommonMegTransform::H8RangeClampThenDispatch &&
           command.range_parameter_index==0xFFU) {
            error="QS300 Voice Common MEG command is missing its H8 clamp selector";
            commands={}; return false;
        }
    }
    return true;
}

namespace {
std::int32_t signed_word_value(std::uint16_t value) noexcept {
    return (value & 0x8000U) != 0U
        ? static_cast<std::int32_t>(value) - 0x10000
        : static_cast<std::int32_t>(value);
}

bool clamp_signed_h8_word(std::uint16_t raw,
                          const Swp00H8CommonParameterRange& range,
                          std::uint16_t& normalized,
                          std::string& error) noexcept {
    if (range.lower > range.upper) {
        error = "QS300 H8 0x28F7C lower bound exceeds upper bound";
        return false;
    }
    auto value = signed_word_value(raw);
    if (value < static_cast<std::int32_t>(range.lower))
        value = range.lower;
    if (value > static_cast<std::int32_t>(range.upper))
        value = range.upper;
    normalized = static_cast<std::uint16_t>(value & 0xFFFF);
    return true;
}
} // namespace

bool Swp00H8VoiceCommonMegCommandBuilder::normalize(
    const Swp00VoiceCommonMegCommand& command,
    const std::array<Swp00H8CommonParameterRange,10>& ranges,
    std::uint16_t& normalized_value,
    std::string& error) const noexcept {
    error.clear();
    normalized_value = command.raw_value;
    if (command.transform != Swp00VoiceCommonMegTransform::H8RangeClampThenDispatch)
        return true;
    if (command.range_parameter_index >= ranges.size()) {
        error = "QS300 H8 Voice Common command has an invalid 0x28F7C selector";
        return false;
    }
    return clamp_signed_h8_word(command.raw_value,
                                ranges[command.range_parameter_index],
                                normalized_value,error);
}

bool Swp00H8VoiceCommonMegCommandBuilder::normalize_first_five(
    const std::array<std::uint16_t,5>& staged_values,
    const std::array<Swp00H8CommonParameterRange,10>& ranges,
    std::array<std::uint16_t,5>& normalized_values,
    std::string& error) const noexcept {
    error.clear();
    for (std::size_t i=0;i<staged_values.size();++i) {
        if (!clamp_signed_h8_word(staged_values[i],ranges[i],
                                  normalized_values[i],error)) {
            normalized_values = {};
            return false;
        }
    }
    return true;
}

} // namespace qs300
