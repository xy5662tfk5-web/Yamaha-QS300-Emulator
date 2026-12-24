#include "qs300/swp00_h8_part_effect_state.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {
namespace {

constexpr std::array<std::uint8_t, 14> kDrySetter{{
    0x0CU, 0x91U, 0x01U, 0x00U, 0x6BU, 0x20U, 0x00U,
    0x61U, 0x15U, 0x58U, 0x6EU, 0x81U, 0x00U, 0x11U
}};

constexpr std::array<std::uint8_t, 98> kReverbSetter{{
    0x5EU, 0x02U, 0xA3U, 0xECU, 0x0CU, 0x9EU, 0x01U, 0x00U,
    0x6BU, 0x25U, 0x00U, 0x61U, 0x15U, 0x58U, 0x6EU, 0xDEU,
    0x00U, 0x13U, 0x01U, 0x00U, 0x6BU, 0x25U, 0x00U, 0x61U,
    0x15U, 0x58U, 0x6EU, 0x5DU, 0x00U, 0xE3U, 0xADU, 0x01U,
    0x46U, 0x08U, 0x0CU, 0xE8U, 0x5EU, 0x01U, 0x88U, 0xD2U,
    0x40U, 0x32U, 0x6AU, 0x2DU, 0x00U, 0x61U, 0x1CU, 0x42U,
    0x46U, 0x2AU, 0x01U, 0x00U, 0x6BU, 0x25U, 0x00U, 0x61U,
    0x15U, 0x58U, 0x6EU, 0x5DU, 0x01U, 0x0DU, 0x6AU, 0x2CU,
    0x00U, 0x61U, 0x1CU, 0x43U, 0x1CU, 0xCDU, 0x46U, 0x14U,
    0x6AU, 0xAEU, 0x00U, 0x61U, 0x1CU, 0xD3U, 0x0CU, 0xE8U,
    0x5EU, 0x01U, 0x7BU, 0x28U, 0xFDU, 0x01U, 0x6AU, 0xADU,
    0x00U, 0x61U, 0x1CU, 0xD2U, 0x5EU, 0x02U, 0xA3U, 0xCAU,
    0x54U, 0x70U
}};

constexpr std::array<std::uint8_t, 14> kVariationSetter{{
    0x0CU, 0x91U, 0x01U, 0x00U, 0x6BU, 0x20U, 0x00U,
    0x61U, 0x15U, 0x58U, 0x6EU, 0x81U, 0x00U, 0x14U
}};

constexpr std::array<std::uint8_t, 96> kChorusSetter{{
    0x5EU, 0x02U, 0xA3U, 0xECU, 0x0CU, 0x9EU, 0x01U, 0x00U,
    0x6BU, 0x25U, 0x00U, 0x61U, 0x15U, 0x58U, 0x6EU, 0xDEU,
    0x00U, 0x12U, 0x01U, 0x00U, 0x6BU, 0x25U, 0x00U, 0x61U,
    0x15U, 0x58U, 0x6EU, 0x5DU, 0x00U, 0xE3U, 0xADU, 0x01U,
    0x46U, 0x08U, 0x0CU, 0xE8U, 0x5EU, 0x01U, 0x89U, 0x42U,
    0x40U, 0x32U, 0x6AU, 0x2DU, 0x00U, 0x61U, 0x1CU, 0x42U,
    0x46U, 0x2AU, 0x01U, 0x00U, 0x6BU, 0x25U, 0x00U, 0x61U,
    0x15U, 0x58U, 0x6EU, 0x5DU, 0x01U, 0x0DU, 0x6AU, 0x2CU,
    0x00U, 0x61U, 0x1CU, 0x43U, 0x1CU, 0xCDU, 0x46U, 0x14U,
    0x6AU, 0xAEU, 0x00U, 0x61U, 0x1CU, 0xD4U, 0x0CU, 0xE8U,
    0x5EU, 0x01U, 0x7BU, 0x96U, 0xFDU, 0x01U, 0x6AU, 0xADU,
    0x00U, 0x61U, 0x1CU, 0xD2U, 0x5EU, 0x02U, 0xA3U, 0xCAU
}};

template <std::size_t N>
bool matches(const std::vector<std::uint8_t>& rom, std::size_t address,
             const std::array<std::uint8_t, N>& expected) noexcept {
    return address <= rom.size() && N <= rom.size() - address &&
        std::equal(expected.begin(), expected.end(), rom.begin() +
            static_cast<std::vector<std::uint8_t>::difference_type>(address));
}

} // namespace

bool Swp00H8PartEffectState::load(
    const FirmwareRomSet& firmware, std::string& error) {
    if (!firmware.ready()) {
        clear();
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), error);
}

bool Swp00H8PartEffectState::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom, std::string& error) {
    clear();
    error.clear();
    if (rom.size() != kRomBytes) {
        error = "Normalized QS300 SubCPU ROM must be exactly 512 KiB";
        return false;
    }
    if (!matches(rom, kDrySetterAddress, kDrySetter) ||
        !matches(rom, kReverbSetterAddress, kReverbSetter) ||
        !matches(rom, kVariationSetterAddress, kVariationSetter) ||
        !matches(rom, kChorusSetterAddress, kChorusSetter)) {
        error = "QS300 H8 PartState effect-writer instruction sequence mismatch";
        return false;
    }
    m_ready = true;
    return true;
}

void Swp00H8PartEffectState::clear() noexcept {
    m_ready = false;
    m_part_state.fill(0U);
}

bool Swp00H8PartEffectState::load_snapshot(
    const std::vector<std::uint8_t>& part_state, std::string& error) {
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 PartState writer is not validated against firmware";
        return false;
    }
    if (part_state.size() < kSnapshotBytes) {
        error = "QS300 PartState snapshot must include byte +0x10D";
        return false;
    }
    std::copy_n(part_state.begin(), kSnapshotBytes, m_part_state.begin());
    return true;
}

bool Swp00H8PartEffectState::load_snapshot(
    const std::array<std::uint8_t, kSnapshotBytes>& part_state,
    std::string& error) {
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 PartState writer is not validated against firmware";
        return false;
    }
    m_part_state = part_state;
    return true;
}

bool Swp00H8PartEffectState::copy_snapshot(
    std::array<std::uint8_t, kSnapshotBytes>& part_state,
    std::string& error) const noexcept {
    error.clear();
    part_state = {};
    if (!m_ready) {
        error = "QS300 H8 PartState writer is not validated against firmware";
        return false;
    }
    part_state = m_part_state;
    return true;
}

Swp00H8PartEffectUpdate Swp00H8PartEffectState::update_for_reverb(
    std::uint8_t object_mode, std::uint8_t mode_tag,
    const Swp00H8PartEffectMode& mode) noexcept {
    if (object_mode == 1U)
        return Swp00H8PartEffectUpdate::ReverbImmediate;
    if (mode.global_send_mode == 0U &&
        mode_tag == mode.global_mode_selector)
        return Swp00H8PartEffectUpdate::ReverbMatchingModeRefresh;
    return Swp00H8PartEffectUpdate::None;
}

Swp00H8PartEffectUpdate Swp00H8PartEffectState::update_for_chorus(
    std::uint8_t object_mode, std::uint8_t mode_tag,
    const Swp00H8PartEffectMode& mode) noexcept {
    if (object_mode == 1U)
        return Swp00H8PartEffectUpdate::ChorusImmediate;
    if (mode.global_send_mode == 0U &&
        mode_tag == mode.global_mode_selector)
        return Swp00H8PartEffectUpdate::ChorusMatchingModeRefresh;
    return Swp00H8PartEffectUpdate::None;
}

bool Swp00H8PartEffectState::write(
    Swp00H8PartEffectParameter parameter, std::uint8_t value,
    const Swp00H8PartEffectMode& mode,
    Swp00H8PartEffectWriteResult& result,
    std::string& error) noexcept {
    result = {};
    error.clear();
    if (!m_ready) {
        error = "QS300 H8 PartState writer is not validated against firmware";
        return false;
    }

    const auto offset = static_cast<std::size_t>(parameter);
    switch (parameter) {
    case Swp00H8PartEffectParameter::DryScale:
    case Swp00H8PartEffectParameter::ChorusScale:
    case Swp00H8PartEffectParameter::ReverbScale:
    case Swp00H8PartEffectParameter::VariationScale:
        break;
    default:
        error = "Unsupported QS300 PartState effect parameter";
        return false;
    }

    m_part_state[offset] = value;
    result.part_state_offset = static_cast<std::uint8_t>(offset);
    result.value = value;

    const auto object_mode = m_part_state[0xE3U];
    const auto mode_tag = m_part_state[0x10DU];
    switch (parameter) {
    case Swp00H8PartEffectParameter::ReverbScale:
        result.update = update_for_reverb(object_mode, mode_tag, mode);
        break;
    case Swp00H8PartEffectParameter::ChorusScale:
        result.update = update_for_chorus(object_mode, mode_tag, mode);
        break;
    case Swp00H8PartEffectParameter::DryScale:
    case Swp00H8PartEffectParameter::VariationScale:
    default:
        result.update = Swp00H8PartEffectUpdate::None;
        break;
    }
    return true;
}

bool Swp00H8PartEffectState::read(
    std::size_t part_state_offset, std::uint8_t& value) const noexcept {
    if (!m_ready || part_state_offset >= m_part_state.size())
        return false;
    value = m_part_state[part_state_offset];
    return true;
}

Swp00H8PartEffectScales Swp00H8PartEffectState::scales() const noexcept {
    Swp00H8PartEffectScales result{};
    if (!m_ready)
        return result;
    result.dry_scale = m_part_state[0x11U];
    result.chorus_scale = m_part_state[0x12U];
    result.reverb_scale = m_part_state[0x13U];
    result.variation_scale = m_part_state[0x14U];
    result.object_mode = m_part_state[0xE3U];
    result.mode_tag = m_part_state[0x10DU];
    return result;
}

} // namespace qs300
