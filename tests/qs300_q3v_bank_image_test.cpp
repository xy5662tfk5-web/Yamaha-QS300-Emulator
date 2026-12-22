#include "qs300/q3v_bank_image.hpp"

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void set_name(std::uint8_t* target, const std::string& name) {
    for (std::size_t i = 0; i < name.size() && i < 10U; ++i) {
        target[i] = static_cast<std::uint8_t>(name[i]);
    }
}
}

int main() {
    std::vector<std::uint8_t> bytes(qs300::Q3VBankImage::kFileBytes, 0U);
    const std::string magic = "YQ3VIC     V1.00";
    for (std::size_t i = 0; i < magic.size(); ++i) {
        bytes[i] = static_cast<std::uint8_t>(magic[i]);
    }

    // Slot 0: a three-Element voice.
    auto* extension = bytes.data() + qs300::Q3VBankImage::kSlotExtensionOffset;
    extension[0] = 0x12U;
    extension[15] = 0x34U;

    auto* common = bytes.data() + qs300::Q3VBankImage::kCommonOffset;
    set_name(common, "TestVoice");
    common[0x0AU] = 0x05U;
    common[0x0BU] = 0x07U;
    common[0x0CU] = 91U;

    // Slot 1: one-Element voice.
    auto* common1 = common + qs300::Q3VBankImage::kCommonBytes;
    set_name(common1, "Single");
    common1[0x0BU] = 0x01U;
    common1[0x0CU] = 80U;

    // One 80-byte Element pool record.
    auto* element = bytes.data() + qs300::Q3VBankImage::kElementPoolOffset;
    element[0x00U] = 0x01U;
    element[0x01U] = 0x57U; // Wave Number 215
    element[0x02U] = 0U;
    element[0x03U] = 127U;
    element[0x04U] = 1U;
    element[0x05U] = 127U;

    // Preserve the opaque per-slot trailer without interpreting it.
    auto* trailer = bytes.data() + qs300::Q3VBankImage::kTrailerOffset;
    trailer[0] = 0x47U;
    trailer[1] = 0x14U;
    trailer[2] = 0x15U;

    qs300::Q3VBankImage image;
    std::string error;
    if (!image.load(bytes, error) || !image.ready()) return EXIT_FAILURE;

    const auto& summary = image.summary();
    if (summary.voice_count != 128U ||
        summary.element_pool_capacity != 280U ||
        summary.active_elements_from_voice_masks != 4U ||
        summary.voices_with_one_element != 1U ||
        summary.voices_with_three_elements != 1U ||
        summary.file_size != 0x8000U)
        return EXIT_FAILURE;

    const auto* voice0 = image.voice(0U);
    const auto* voice1 = image.voice(1U);
    if (voice0 == nullptr || voice1 == nullptr ||
        voice0->name != "TestVoice" ||
        voice0->category != 0x05U ||
        voice0->element_switch_mask != 0x07U ||
        voice0->element_count != 3U ||
        voice0->voice_level != 91U ||
        voice0->slot_extension_raw[0] != 0x12U ||
        voice0->slot_extension_raw[15] != 0x34U ||
        voice0->trailer_raw[0] != 0x47U ||
        voice0->trailer_raw[1] != 0x14U ||
        voice0->trailer_raw[2] != 0x15U)
        return EXIT_FAILURE;

    if (voice1->name != "Single" || voice1->element_count != 1U ||
        image.voice(128U) != nullptr)
        return EXIT_FAILURE;

    if (image.element_pool().size() != 280U ||
        image.element_pool()[0].pool_slot != 0U ||
        image.element_pool()[0].wave_number != 215U ||
        image.element_pool()[0].note_low != 0U ||
        image.element_pool()[0].note_high != 127U ||
        image.element_pool()[0].velocity_low != 1U ||
        image.element_pool()[0].velocity_high != 127U)
        return EXIT_FAILURE;

    // A malformed Element Switch mask is rejected.
    auto malformed = bytes;
    malformed[qs300::Q3VBankImage::kCommonOffset + 0x0BU] = 0x10U;
    qs300::Q3VBankImage rejected;
    if (rejected.load(malformed, error) || rejected.ready() || error.empty())
        return EXIT_FAILURE;

    // A partial/single-Voice Q3V file is not silently treated as a full bank.
    malformed = bytes;
    malformed.pop_back();
    if (rejected.load(malformed, error) || rejected.ready())
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
