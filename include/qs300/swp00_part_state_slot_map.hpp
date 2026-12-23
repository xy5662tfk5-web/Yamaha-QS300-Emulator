#pragma once
#include "qs300/firmware_rom_set.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
namespace qs300 {
struct Swp00PartStateSlotSelection {
 std::uint8_t requested_index{};
 std::uint8_t normalized_index{};
 std::uint8_t slot_index{};
 std::uint32_t state_address{};
};
// Reproduces the H8 part-state slot selection at SubCPU ROM 0x24A0..0x24F7.
// The higher-level meaning of the caller's input bytes remains unassigned.
class Swp00PartStateSlotMap final {
public:
 static constexpr std::size_t kRomBytes=0x80000;
 static constexpr std::size_t kTableOffset=0x38C88;
 static constexpr std::size_t kTableEntries=32;
 static constexpr std::uint32_t kStateBase=0x60C5AE;
 static constexpr std::uint32_t kStateStride=0x120;
 static constexpr std::uint32_t kSelectedSlotRamAddress=0x611561;
 static constexpr std::uint32_t kStatePointerRamAddress=0x611558;
 static constexpr std::uint32_t kStateIndexFieldOffset=0x10D;
 bool load(const FirmwareRomSet& firmware,std::string& error);
 bool load_normalized_subcpu(const std::vector<std::uint8_t>& sub_cpu,std::string& error);
 void clear() noexcept;
 bool ready() const noexcept { return m_ready; }
 const std::array<std::uint8_t,kTableEntries>& table() const noexcept { return m_table; }
 bool resolve(std::uint8_t requested_index,std::uint8_t routing_code,
              Swp00PartStateSlotSelection& selection) const noexcept;
 static std::uint32_t state_address(std::uint8_t slot_index) noexcept;
private:
 bool m_ready{};
 std::array<std::uint8_t,kTableEntries> m_table{};
};
} // namespace qs300
