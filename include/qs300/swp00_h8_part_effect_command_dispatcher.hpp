#pragma once

#include "qs300/swp00_h8_part_effect_state.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {

// H8 parameter handler input at 0x03000: R0H is the parameter ID,
// R1L is the byte value, R0L is a group/tag, and RAM 0x611F03 selects
// one of two function-pointer tables.
struct Swp00H8PartEffectCommand {
    std::uint8_t parameter_id{};
    std::uint8_t value{};
    std::uint8_t parameter_group{};
    std::uint8_t routing_flag_611f03{};
};

struct Swp00H8PartEffectCommandResult {
    std::uint8_t parameter_id{};
    std::uint8_t parameter_group{};
    std::uint32_t handler_address{};
    bool routed_to_noop{};
    bool part_state_updated{};
    Swp00H8PartEffectParameter parameter{
        Swp00H8PartEffectParameter::DryScale};
    Swp00H8PartEffectWriteResult write{};
};

class Swp00H8PartEffectCommandDispatcher final {
public:
    static constexpr std::size_t kRomBytes = 0x80000U;
    static constexpr std::size_t kCodeAddress = 0x03026U;
    static constexpr std::size_t kCodeBytes = 70U;
    static constexpr std::size_t kNormalTableAddress = 0x2F444U;
    static constexpr std::size_t kAlternateTableAddress = 0x2F644U;
    static constexpr std::size_t kTableEntries = 128U;
    static constexpr std::uint32_t kNoopHandler = 0x0306EU;

    inline static constexpr std::array<std::uint8_t, kCodeBytes> kDispatchCode{{
        0x6AU,0x2BU,0x00U,0x61U,0x1FU,0x03U,0xABU,0x01U,
        0x46U,0x1CU,0x0CU,0xEBU,0x17U,0x53U,0x17U,0x73U,
        0x10U,0x33U,0x10U,0x33U,0x0CU,0x69U,0x0CU,0xE0U,
        0x0CU,0xC8U,0x01U,0x00U,0x78U,0x30U,0x6BU,0x24U,
        0x00U,0x02U,0xF6U,0x44U,0x40U,0x1AU,0x0CU,0xEBU,
        0x17U,0x53U,0x17U,0x73U,0x10U,0x33U,0x10U,0x33U,
        0x0CU,0x69U,0x0CU,0xE0U,0x0CU,0xC8U,0x01U,0x00U,
        0x78U,0x30U,0x6BU,0x24U,0x00U,0x02U,0xF4U,0x44U,
        0x5DU,0x40U,0x5EU,0x02U,0xA3U,0xCAU
    }};

    bool load(const FirmwareRomSet& firmware, std::string& error);
    bool load_normalized_subcpu(const std::vector<std::uint8_t>& normalized_sub_cpu,
                                std::string& error);
    void clear() noexcept;
    bool ready() const noexcept { return m_ready; }

    bool resolve(const Swp00H8PartEffectCommand& command,
                 Swp00H8PartEffectCommandResult& result,
                 std::string& error) const noexcept;

    bool dispatch(Swp00H8PartEffectState& part_state,
                  const Swp00H8PartEffectCommand& command,
                  const Swp00H8PartEffectMode& mode,
                  Swp00H8PartEffectCommandResult& result,
                  std::string& error) const noexcept;

private:
    bool m_ready{};
    std::array<std::uint32_t,kTableEntries> m_normal_handlers{};
    std::array<std::uint32_t,kTableEntries> m_alternate_handlers{};

    static std::uint32_t read_be32(const std::vector<std::uint8_t>& rom,
                                   std::size_t address) noexcept;
    static bool parameter_for_handler(std::uint32_t address,
                                      Swp00H8PartEffectParameter& parameter) noexcept;
};

} // namespace qs300
