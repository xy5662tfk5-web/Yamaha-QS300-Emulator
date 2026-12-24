#include "qs300/swp00_h8_meg_register_writer.hpp"

#include <cstddef>
#include <cstdint>

namespace qs300 {
namespace {
bool range_ok(std::size_t size, std::size_t offset, std::size_t count) noexcept {
    return offset <= size && count <= size - offset;
}
} // namespace

bool Swp00H8MegRegisterWriter::load(
    const FirmwareRomSet& firmware, std::string& error) {
    if (!firmware.ready()) {
        clear();
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), error);
}

bool Swp00H8MegRegisterWriter::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom, std::string& error) {
    clear();
    error.clear();
    if (rom.size() != kSubCpuRomBytes ||
        !range_ok(rom.size(), kOffsetBiasTableAddress, kOffsetBiasTableEntries)) {
        error = "Normalized QS300 SubCPU ROM has an invalid size or offset-bias table range";
        return false;
    }

    for (std::size_t i = 0; i < m_offset_bias.size(); ++i) {
        const auto kind = rom[kOffsetBiasTableAddress + i];
        if (kind > kOffsetBias600056) {
            clear();
            error = "QS300 H8 offset-bias table contains an unsupported bias selector";
            return false;
        }
        m_offset_bias[i] = kind;
    }
    m_ready = true;
    return true;
}

void Swp00H8MegRegisterWriter::clear() noexcept {
    m_ready = false;
    m_offset_bias.fill(0U);
}

bool Swp00H8MegRegisterWriter::write_word(
    Swp00MegRegisterFile& registers, std::uint16_t base,
    std::size_t index, std::uint16_t value) noexcept {
    const auto address = static_cast<std::uint16_t>(
        static_cast<std::size_t>(base) + index * 2U);
    const auto high = static_cast<std::uint8_t>(value >> 8U);
    const auto low = static_cast<std::uint8_t>(value & 0x00FFU);
    return registers.write_byte(address, high) &&
           registers.write_byte(static_cast<std::uint16_t>(address + 1U), low);
}

bool Swp00H8MegRegisterWriter::write_constant_batch(
    const std::uint8_t* index_map, std::size_t count,
    const std::array<std::uint16_t, Swp00MegRegisterFile::kConstantRegisterCount>& shadow,
    std::uint8_t update_guard_600043,
    Swp00MegRegisterFile& registers,
    Swp00H8MegRegisterWriteResult& result,
    std::string& error) const noexcept {
    result = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG register writer is not loaded from firmware";
        return false;
    }
    if (update_guard_600043 != 0U) {
        result.skipped_by_update_guard = true;
        return true;
    }
    if (count > 0xFFU || (count != 0U && index_map == nullptr)) {
        error = "QS300 H8 constant writer expects an 8-bit count and a valid index map";
        return false;
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (index_map[i] >= Swp00MegRegisterFile::kConstantRegisterCount) {
            error = "QS300 H8 constant writer index is outside the 192-word bank";
            return false;
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto index = static_cast<std::size_t>(index_map[i]);
        if (!write_word(registers, Swp00MegRegisterFile::kConstantBase,
                        index, shadow[index])) {
            result = {};
            error = "QS300 H8 constant writer could not address the SWP00 constant bank";
            return false;
        }
        ++result.words_written;
    }
    return true;
}

bool Swp00H8MegRegisterWriter::write_conditional_constant_batch(
    const std::uint8_t* index_map, std::size_t count,
    const std::array<std::uint16_t, Swp00MegRegisterFile::kConstantRegisterCount>& shadow,
    std::uint8_t update_guard_600043,
    std::uint8_t update_state_600349,
    Swp00MegRegisterFile& registers,
    Swp00H8MegRegisterWriteResult& result,
    std::string& error) const noexcept {
    result = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG register writer is not loaded from firmware";
        return false;
    }
    // H8 0x277A6 checks 0x600043 first, then 0x600349; either nonzero
    // value suppresses the entire batch.
    if (update_guard_600043 != 0U || update_state_600349 != 0U) {
        result.skipped_by_update_guard = true;
        return true;
    }
    if (count > 0xFFU || (count != 0U && index_map == nullptr)) {
        error = "QS300 H8 conditional constant writer expects an 8-bit count and a valid index map";
        return false;
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (index_map[i] >= Swp00MegRegisterFile::kConstantRegisterCount) {
            error = "QS300 H8 conditional constant writer index is outside the 192-word bank";
            return false;
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto index = static_cast<std::size_t>(index_map[i]);
        if (!write_word(registers, Swp00MegRegisterFile::kConstantBase,
                        index, shadow[index])) {
            result = {};
            error = "QS300 H8 conditional constant writer could not address the SWP00 constant bank";
            return false;
        }
        ++result.words_written;
    }
    return true;
}

bool Swp00H8MegRegisterWriter::write_offset_batch(
    const std::uint8_t* index_map, std::size_t count,
    const std::array<std::uint16_t, Swp00MegRegisterFile::kOffsetRegisterCount>& shadow,
    std::uint16_t state_600054, std::uint16_t state_600056,
    std::uint8_t update_guard_600043,
    Swp00MegRegisterFile& registers,
    Swp00H8MegRegisterWriteResult& result,
    std::string& error) const noexcept {
    result = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 MEG register writer is not loaded from firmware";
        return false;
    }
    if (update_guard_600043 != 0U) {
        result.skipped_by_update_guard = true;
        return true;
    }
    if (count > 0xFFU || (count != 0U && index_map == nullptr)) {
        error = "QS300 H8 offset writer expects an 8-bit count and a valid index map";
        return false;
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (index_map[i] >= Swp00MegRegisterFile::kOffsetRegisterCount) {
            error = "QS300 H8 offset writer index is outside the 64-word bank";
            return false;
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto index = static_cast<std::size_t>(index_map[i]);
        std::uint16_t bias = 0U;
        switch (m_offset_bias[index]) {
        case kOffsetBiasNone:
            break;
        case kOffsetBias600054:
            bias = state_600054;
            break;
        case kOffsetBias600056:
            bias = state_600056;
            break;
        default:
            error = "QS300 H8 offset-bias selector is not supported";
            return false;
        }
        const auto value = static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(shadow[index]) + bias);
        if (!write_word(registers, Swp00MegRegisterFile::kOffsetBase,
                        index, value)) {
            result = {};
            error = "QS300 H8 offset writer could not address the SWP00 offset bank";
            return false;
        }
        ++result.words_written;
    }
    return true;
}

} // namespace qs300
