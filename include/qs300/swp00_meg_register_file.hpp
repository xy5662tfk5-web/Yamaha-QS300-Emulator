#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace qs300 {

// Byte-addressed model of the SWP00 MEG register window. It does not process audio.
class Swp00MegRegisterFile final {
public:
    static constexpr std::uint16_t kControlRegister=0x004U;
    static constexpr std::uint16_t kOffsetBase=0x180U;
    static constexpr std::uint16_t kOffsetEnd=0x1FFU;
    static constexpr std::uint16_t kConstantBase=0x200U;
    static constexpr std::uint16_t kConstantEnd=0x37FU;
    static constexpr std::size_t kOffsetRegisterCount=0x40U;
    static constexpr std::size_t kConstantRegisterCount=0xC0U;

    bool write_byte(std::uint16_t address,std::uint8_t value) noexcept;
    bool read_byte(std::uint16_t address,std::uint8_t& value) const noexcept;
    bool read_offset_word(std::size_t index,std::uint16_t& value) const noexcept;
    bool read_constant_word(std::size_t index,std::uint16_t& value) const noexcept;
    void load_words(const std::array<std::uint16_t,kOffsetRegisterCount>& offsets,
                    const std::array<std::uint16_t,kConstantRegisterCount>& constants,
                    std::uint8_t meg_control) noexcept;
    std::uint8_t meg_control() const noexcept { return m_meg_control; }
    void reset() noexcept;
private:
    std::array<std::uint16_t,kOffsetRegisterCount> m_offsets{};
    std::array<std::uint16_t,kConstantRegisterCount> m_constants{};
    std::uint8_t m_meg_control{};
};
} // namespace qs300
