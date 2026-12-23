#include "qs300/factory_voice_bank.hpp"

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
constexpr std::size_t kMainNameTable = 0x02CF82U;
constexpr std::size_t kSubVoiceTable = 0x064094U;

void set_name(std::uint8_t* target, const std::string& name) {
    for (std::size_t i = 0; i < name.size() && i < 10U; ++i)
        target[i] = static_cast<std::uint8_t>(name[i]);
}
}

int main() {
    std::vector<std::uint8_t> main_cpu(0x200000U, 0U);
    std::vector<std::uint8_t> sub_cpu(0x080000U, 0U);

    // Reproduce the audited factory element-count distribution so that the
    // synthetic table has the same final boundary as the actual QS300 ROM.
    std::vector<unsigned> counts;
    counts.push_back(3U); // CrystaLake: three enabled Elements
    counts.push_back(1U);
    counts.push_back(1U);
    for (unsigned i = 0; i < 23U; ++i) counts.push_back(2U);
    for (unsigned i = 0; i < 39U; ++i) counts.push_back(3U);
    for (unsigned i = 0; i < 63U; ++i) counts.push_back(4U);
    if (counts.size() != 128U) return EXIT_FAILURE;

    std::size_t cursor = kSubVoiceTable;
    for (std::size_t i = 0; i < counts.size(); ++i) {
        auto* common = sub_cpu.data() + cursor;
        const std::string name = (i == 0U) ? "CrystaLake" : "Voice";
        set_name(common, name);
        common[0x0AU] = (i == 0U) ? 0x0CU : 0x00U;
        common[0x0BU] = static_cast<std::uint8_t>((1U << counts[i]) - 1U);
        if (i == 0U) {
            common[0x0CU] = 91U;
            common[0x0DU] = 80U;
            common[0x0EU] = 48U;
            common[0x0FU] = 73U;
            common[0x10U] = 48U;
            common[0x12U] = 6U;
            common[0x13U] = 0U;
            common[0x20U] = 1U;
        }
        cursor += 0x3DU;

        for (unsigned e = 0; e < counts[i]; ++e) {
            auto* element = sub_cpu.data() + cursor;
            const unsigned wave = (i == 0U && e == 0U) ? 215U :
                                  (i == 0U ? 227U : 37U);
            element[0x00U] = static_cast<std::uint8_t>((wave >> 7U) & 0x7FU);
            element[0x01U] = static_cast<std::uint8_t>(wave & 0x7FU);
            element[0x02U] = 0U;
            element[0x03U] = 127U;
            element[0x04U] = 1U;
            element[0x05U] = 127U;
            element[0x0FU] = (i == 0U && e > 0U) ? 0x4FU : 0x40U;
            element[0x10U] = (i == 0U && e == 1U) ? 0x3BU :
                              (i == 0U && e == 2U) ? 0x47U : 0x40U;
            element[0x11U] = 0U;
            element[0x21U] = (i == 0U && e > 0U) ? 10U : 4U;
            element[0x23U] = (i == 0U && e > 0U) ? 61U : 127U;
            element[0x39U] = (i == 0U && e == 0U) ? 110U : 127U;
            element[0x43U] = (i == 0U) ? static_cast<std::uint8_t>(e * 7U) : 7U;
            element[0x47U] = (i == 0U && e > 0U) ? 22U : 46U;
            element[0x48U] = (i == 0U && e == 0U) ? 16U : 63U;
            if (i == 0U && e == 0U) {
                element[0x4DU] = 0x12U;
                element[0x4EU] = 0x34U;
                element[0x4FU] = 0x43U; // +3
            } else if (i == 0U && e == 1U) {
                element[0x4DU] = 0x7FU;
                element[0x4EU] = 0x7FU; // maximum 14-bit offset
                element[0x4FU] = 0x39U; // -7
            } else if (i == 0U && e == 2U) {
                element[0x4DU] = 0x00U;
                element[0x4EU] = 0x7FU;
                element[0x4FU] = 0x47U; // +7
            }
            cursor += 0x50U;
        }
        sub_cpu[cursor++] = 0U;

        auto* main_name = main_cpu.data() + kMainNameTable + i * 12U;
        set_name(main_name, name);
        main_name[11U] = (i == 0U) ? 0x0CU : 0x00U;
    }
    if (cursor != 0x06E2D4U) return EXIT_FAILURE;

    qs300::FactoryVoiceBank bank;
    std::string error;
    if (!bank.load_normalized_regions(main_cpu, sub_cpu, error)) return EXIT_FAILURE;
    if (!bank.ready() || bank.summary().voices != 128U ||
        bank.summary().active_elements != 420U ||
        bank.summary().name_matches != 128U ||
        bank.summary().category_matches != 128U ||
        bank.summary().table_end_offset != 0x06E2D4U)
        return EXIT_FAILURE;

    const auto* voice = bank.voice(1U);
    if (voice == nullptr || voice->name != "CrystaLake" ||
        voice->element_switch_mask != 0x07U || voice->elements.size() != 3U ||
        voice->voice_level != 91U || voice->velocity_sensitivity_depth != 80U ||
        voice->velocity_sensitivity_offset != 48U || voice->reverb_send != 73U ||
        voice->chorus_send != 48U || voice->variation_type_msb != 6U ||
        voice->variation_type_lsb != 0U || voice->play_mode != 1U)
        return EXIT_FAILURE;

    if (voice->elements[0].number != 1U || voice->elements[0].wave_number != 215U ||
        voice->elements[0].note_low != 0U || voice->elements[0].note_high != 127U ||
        voice->elements[0].velocity_low != 1U || voice->elements[0].velocity_high != 127U ||
        voice->elements[0].note_shift != 0 || voice->elements[0].detune_cents != 0 ||
        voice->elements[0].address_offset != 0x0934U ||
        voice->elements[0].resonance_sensitivity != 3 ||
        voice->elements[0].raw[0x4DU] != 0x12U ||
        voice->elements[0].raw[0x4EU] != 0x34U)
        return EXIT_FAILURE;
    if (voice->elements[1].number != 2U || voice->elements[1].wave_number != 227U ||
        voice->elements[1].note_shift != 15 || voice->elements[1].detune_cents != -5 ||
        voice->elements[1].address_offset != 0x3FFFU ||
        voice->elements[1].resonance_sensitivity != -7)
        return EXIT_FAILURE;
    if (voice->elements[2].number != 3U || voice->elements[2].wave_number != 227U ||
        voice->elements[2].note_shift != 15 || voice->elements[2].detune_cents != 7 ||
        voice->elements[2].address_offset != 0x007FU ||
        voice->elements[2].resonance_sensitivity != 7)
        return EXIT_FAILURE;
    if (bank.voice(0U) != nullptr || bank.voice(129U) != nullptr) return EXIT_FAILURE;

    // Corrupting the first record terminator must make the whole bank reject.
    auto malformed = sub_cpu;
    malformed[kSubVoiceTable + 0x3DU + 3U * 0x50U] = 1U;
    qs300::FactoryVoiceBank rejected;
    if (rejected.load_normalized_regions(main_cpu, malformed, error) ||
        rejected.ready() || error.empty())
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
