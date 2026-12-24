#include "qs300/swp00_h8_part_effect_state.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require(bool value) {
    if (!value)
        std::exit(EXIT_FAILURE);
}
}

int main() {
    std::vector<std::uint8_t> rom(qs300::Swp00H8PartEffectState::kRomBytes, 0U);
    const std::vector<std::uint8_t> dry{
        0x0C,0x91,0x01,0x00,0x6B,0x20,0x00,0x61,0x15,0x58,0x6E,0x81,0x00,0x11
    };
    const std::vector<std::uint8_t> reverb{
        0x5E,0x02,0xA3,0xEC,0x0C,0x9E,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,
        0x6E,0xDE,0x00,0x13,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,0x6E,0x5D,
        0x00,0xE3,0xAD,0x01,0x46,0x08,0x0C,0xE8,0x5E,0x01,0x88,0xD2,0x40,0x32,
        0x6A,0x2D,0x00,0x61,0x1C,0x42,0x46,0x2A,0x01,0x00,0x6B,0x25,0x00,0x61,
        0x15,0x58,0x6E,0x5D,0x01,0x0D,0x6A,0x2C,0x00,0x61,0x1C,0x43,0x1C,0xCD,
        0x46,0x14,0x6A,0xAE,0x00,0x61,0x1C,0xD3,0x0C,0xE8,0x5E,0x01,0x7B,0x28,
        0xFD,0x01,0x6A,0xAD,0x00,0x61,0x1C,0xD2,0x5E,0x02,0xA3,0xCA,0x54,0x70
    };
    const std::vector<std::uint8_t> variation{
        0x0C,0x91,0x01,0x00,0x6B,0x20,0x00,0x61,0x15,0x58,0x6E,0x81,0x00,0x14
    };
    const std::vector<std::uint8_t> chorus{
        0x5E,0x02,0xA3,0xEC,0x0C,0x9E,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,
        0x6E,0xDE,0x00,0x12,0x01,0x00,0x6B,0x25,0x00,0x61,0x15,0x58,0x6E,0x5D,
        0x00,0xE3,0xAD,0x01,0x46,0x08,0x0C,0xE8,0x5E,0x01,0x89,0x42,0x40,0x32,
        0x6A,0x2D,0x00,0x61,0x1C,0x42,0x46,0x2A,0x01,0x00,0x6B,0x25,0x00,0x61,
        0x15,0x58,0x6E,0x5D,0x01,0x0D,0x6A,0x2C,0x00,0x61,0x1C,0x43,0x1C,0xCD,
        0x46,0x14,0x6A,0xAE,0x00,0x61,0x1C,0xD4,0x0C,0xE8,0x5E,0x01,0x7B,0x96,
        0xFD,0x01,0x6A,0xAD,0x00,0x61,0x1C,0xD2,0x5E,0x02,0xA3,0xCA
    };
    std::copy(dry.begin(), dry.end(), rom.begin() + qs300::Swp00H8PartEffectState::kDrySetterAddress);
    std::copy(reverb.begin(), reverb.end(), rom.begin() + qs300::Swp00H8PartEffectState::kReverbSetterAddress);
    std::copy(variation.begin(), variation.end(), rom.begin() + qs300::Swp00H8PartEffectState::kVariationSetterAddress);
    std::copy(chorus.begin(), chorus.end(), rom.begin() + qs300::Swp00H8PartEffectState::kChorusSetterAddress);

    qs300::Swp00H8PartEffectState state;
    std::string error;
    require(state.load_normalized_subcpu(rom, error));
    require(state.ready());

    // Snapshot carries the H8 branch bytes +0xE3 and +0x10D.
    std::vector<std::uint8_t> snapshot(qs300::Swp00H8PartEffectState::kSnapshotBytes, 0U);
    snapshot[0xE3U] = 0U;
    snapshot[0x10DU] = 3U;
    require(state.load_snapshot(snapshot, error));

    qs300::Swp00H8PartEffectMode mode{};
    mode.global_send_mode = 0U;
    mode.global_mode_selector = 3U;

    qs300::Swp00H8PartEffectWriteResult result{};
    require(state.write(qs300::Swp00H8PartEffectParameter::DryScale, 27U, mode, result, error));
    require(result.part_state_offset == 0x11U && result.value == 27U);
    require(result.update == qs300::Swp00H8PartEffectUpdate::None);

    require(state.write(qs300::Swp00H8PartEffectParameter::VariationScale, 89U, mode, result, error));
    require(result.part_state_offset == 0x14U && result.value == 89U);
    require(result.update == qs300::Swp00H8PartEffectUpdate::None);

    // Reverb/Chorus invoke effect update only for object-mode 1, or when
    // global-send mode is zero and the PartState tag matches 0x611C43.
    require(state.write(qs300::Swp00H8PartEffectParameter::ReverbScale, 71U, mode, result, error));
    require(result.part_state_offset == 0x13U && result.value == 71U);
    require(result.update == qs300::Swp00H8PartEffectUpdate::ReverbMatchingModeRefresh);
    require(state.write(qs300::Swp00H8PartEffectParameter::ChorusScale, 62U, mode, result, error));
    require(result.part_state_offset == 0x12U && result.value == 62U);
    require(result.update == qs300::Swp00H8PartEffectUpdate::ChorusMatchingModeRefresh);

    auto scales = state.scales();
    require(scales.dry_scale == 27U && scales.chorus_scale == 62U &&
            scales.reverb_scale == 71U && scales.variation_scale == 89U);
    require(scales.object_mode == 0U && scales.mode_tag == 3U);

    // A mode-tag mismatch suppresses the deferred refresh.
    mode.global_mode_selector = 4U;
    require(state.write(qs300::Swp00H8PartEffectParameter::ReverbScale, 72U, mode, result, error));
    require(result.update == qs300::Swp00H8PartEffectUpdate::None);
    require(state.write(qs300::Swp00H8PartEffectParameter::ChorusScale, 63U, mode, result, error));
    require(result.update == qs300::Swp00H8PartEffectUpdate::None);

    // Nonzero global-send mode suppresses the deferred refresh, but not
    // the direct object-mode-1 path.
    mode.global_send_mode = 1U;
    mode.global_mode_selector = 3U;
    require(state.write(qs300::Swp00H8PartEffectParameter::ReverbScale, 73U, mode, result, error));
    require(result.update == qs300::Swp00H8PartEffectUpdate::None);
    require(state.write(qs300::Swp00H8PartEffectParameter::ChorusScale, 64U, mode, result, error));
    require(result.update == qs300::Swp00H8PartEffectUpdate::None);

    snapshot[0xE3U] = 1U;
    require(state.load_snapshot(snapshot, error));
    require(state.write(qs300::Swp00H8PartEffectParameter::ReverbScale, 74U, mode, result, error));
    require(result.update == qs300::Swp00H8PartEffectUpdate::ReverbImmediate);
    require(state.write(qs300::Swp00H8PartEffectParameter::ChorusScale, 65U, mode, result, error));
    require(result.update == qs300::Swp00H8PartEffectUpdate::ChorusImmediate);

    // Exact-ROM fingerprints are checked before exposing the modeled setters.
    auto malformed = rom;
    malformed[qs300::Swp00H8PartEffectState::kReverbSetterAddress + 17U] ^= 1U;
    qs300::Swp00H8PartEffectState rejected;
    require(!rejected.load_normalized_subcpu(malformed, error));
    require(!rejected.ready() && !error.empty());

    std::vector<std::uint8_t> too_short(0x100U, 0U);
    require(!state.load_snapshot(too_short, error));
    require(!error.empty());
    return EXIT_SUCCESS;
}
