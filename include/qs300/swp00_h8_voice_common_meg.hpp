#pragma once
#include "qs300/factory_voice_bank.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
namespace qs300 {
enum class Swp00VoiceCommonMegTransform : std::uint8_t {
    DirectByte, DirectWord, H8RangeClampThenDispatch
};
struct Swp00H8CommonParameterRange {
    std::int16_t lower{};
    std::int16_t upper{};
};

struct Swp00VoiceCommonMegCommand {
    std::uint8_t common_offset{};
    std::uint8_t source_width_bytes{};
    std::uint16_t raw_value{};
    std::uint32_t staging_address{};
    std::uint32_t mirror_address{};
    std::uint8_t parameter_id{};
    std::uint8_t parameter_group{};
    Swp00VoiceCommonMegTransform transform{Swp00VoiceCommonMegTransform::DirectByte};
    std::uint8_t range_parameter_index{0xFFU};
};
class Swp00H8VoiceCommonMegCommandBuilder final {
public:
    static constexpr std::size_t kCommandCount=9U;
    static constexpr std::size_t kCommonBytes=0x3DU;
    static constexpr std::uint32_t kCommonPointerRam=0x60FDB2U;
    static constexpr std::uint32_t kParameterClampRoutine=0x28F7CU;
    static constexpr std::uint32_t kMegDispatcherRoutine=0x190F6U;
    bool build(const FactoryNormalVoice& voice,
        std::array<Swp00VoiceCommonMegCommand,kCommandCount>& commands,
        std::string& error) const;
    bool build(const std::array<std::uint8_t,kCommonBytes>& common,
        std::array<Swp00VoiceCommonMegCommand,kCommandCount>& commands,
        std::string& error) const;

    bool normalize(const Swp00VoiceCommonMegCommand& command,
        const std::array<Swp00H8CommonParameterRange,10>& ranges,
        std::uint16_t& normalized_value,
        std::string& error) const noexcept;

    bool normalize_first_five(
        const std::array<std::uint16_t,5>& staged_values,
        const std::array<Swp00H8CommonParameterRange,10>& ranges,
        std::array<std::uint16_t,5>& normalized_values,
        std::string& error) const noexcept;
};
} // namespace qs300
