#include "qs300/swp00_meg_firmware_loader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace qs300 {
namespace {
constexpr std::size_t kRomBytes = 0x80000U;
constexpr std::size_t kVariationTableLow = 0x6FF6EU;
constexpr std::size_t kVariationTableHigh = 0x6FFA0U;
constexpr std::size_t kFamilyASelectorTable = 0x38BD2U;
constexpr std::size_t kFamilyBSelectorTable = 0x38BDFU;
constexpr std::size_t kFamilyCSelectorTableMode0 = 0x38BEEU;
constexpr std::size_t kOffsetBiasTable = 0x38C48U;
constexpr std::size_t kFamilyARecordBase = 0x70B94U;
constexpr std::size_t kFamilyBRecordBase = 0x70DD4U;
constexpr std::size_t kFamilyCRecordBaseMode0 = 0x70FE8U;
constexpr std::size_t kDefaultConstantBase = 0x722F4U;
constexpr std::size_t kSendAttenuationTable = 0x2E602U;
constexpr std::size_t kFamilyAParameterBase = 0x72322U;
constexpr std::size_t kFamilyBParameterBase = 0x724C2U;
constexpr std::size_t kFamilyCParameterBase = 0x726A2U;
constexpr std::size_t kFamilyAEffectSelector0 = 0x72DB2U;
constexpr std::size_t kFamilyAEffectSelector1 = 0x72DB7U;
constexpr std::size_t kAConstantIndexTable = 0x72E0CU;
constexpr std::size_t kAOffsetIndexTable = 0x72E39U;
constexpr std::size_t kBConstantIndexTable = 0x72E54U;
constexpr std::size_t kBOffsetIndexTable = 0x72E70U;
constexpr std::size_t kCConstantIndexTable = 0x72E7AU;
constexpr std::size_t kCOffsetIndexTable = 0x72EC9U;
constexpr std::size_t kDefaultConstantIndexTable = 0x72EE4U;
constexpr std::size_t kAConstantCount = 45U;
constexpr std::size_t kAOffsetCount = 27U;
constexpr std::size_t kBConstantCount = 28U;
constexpr std::size_t kBOffsetCount = 10U;
constexpr std::size_t kCConstantCount = 79U;
constexpr std::size_t kCOffsetCount = 27U;
constexpr std::size_t kDefaultConstantCount = 23U;
constexpr std::size_t kARecordBytes = 0x90U;
constexpr std::size_t kBRecordBytes = 0x4CU;
constexpr std::size_t kCRecordBytes = 0xD4U;
constexpr std::uint16_t kOffsetBiasA = 0x6A34U;
constexpr std::uint16_t kOffsetBiasB = 0x83F2U;

std::uint16_t read_be16(const std::vector<std::uint8_t>& rom,
                        std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(rom[offset]) << 8U) |
        static_cast<std::uint16_t>(rom[offset + 1U]));
}

bool range_ok(std::size_t size, std::size_t offset,
              std::size_t bytes) noexcept {
    return offset <= size && bytes <= size - offset;
}

bool fail(Swp00MegFirmwareImage& image, std::string& error,
          const std::string& message) {
    image = {};
    error = message;
    return false;
}

bool read_index_table(const std::vector<std::uint8_t>& rom,
                      std::size_t address, std::size_t count,
                      std::size_t limit, std::array<std::uint8_t, 128>& out,
                      std::string& error, const char* label) {
    if (count > out.size() || !range_ok(rom.size(), address, count)) {
        error = std::string("QS300 MEG ") + label + " index table is outside ROM";
        return false;
    }
    std::array<bool, 192> seen{};
    for (std::size_t i = 0; i < count; ++i) {
        const auto value = rom[address + i];
        if (static_cast<std::size_t>(value) >= limit || seen[value]) {
            error = std::string("QS300 MEG ") + label +
                    " index is duplicated or outside its register workspace";
            return false;
        }
        seen[value] = true;
        out[i] = value;
    }
    return true;
}

std::uint8_t resolve_family_a_selector(
    const std::vector<std::uint8_t>& rom,
    std::uint8_t type, std::uint8_t index) noexcept {
    // H8 0x15FD6..0x16086: index >= 10 is replaced by zero.
    if (index >= 10U)
        index = 0U;
    if (type > 0x13U || type == 0x12U)
        return 0U;
    if (type >= 0x10U) {
        const auto address = kVariationTableHigh +
            static_cast<std::size_t>(type - 0x10U) * 10U + index;
        return address < rom.size() ? rom[address] : 0U;
    }
    if (type <= 4U) {
        const auto address = kVariationTableLow +
            static_cast<std::size_t>(type) * 10U + index;
        return address < rom.size() ? rom[address] : 0U;
    }
    return 0U;
}

bool load_constants(const std::vector<std::uint8_t>& rom,
                    std::size_t address, std::size_t count,
                    const std::array<std::uint8_t, 128>& indices,
                    std::array<std::uint16_t, 192>& constants,
                    std::string& error, const char* label) {
    if (!range_ok(rom.size(), address, count * 2U)) {
        error = std::string("QS300 MEG ") + label + " constants are outside ROM";
        return false;
    }
    for (std::size_t i = 0; i < count; ++i)
        constants[indices[i]] = read_be16(rom, address + i * 2U);
    return true;
}

bool load_offsets(const std::vector<std::uint8_t>& rom,
                  std::size_t address, std::size_t count,
                  const std::array<std::uint8_t, 128>& indices,
                  const std::array<std::uint8_t, 64>& bias_codes,
                  std::array<std::uint16_t, 64>& offsets,
                  std::array<std::uint16_t, 64>& raw_shadow,
                  std::array<bool, 64>& written,
                  std::string& error, const char* label) {
    if (!range_ok(rom.size(), address, count * 2U)) {
        error = std::string("QS300 MEG ") + label + " offsets are outside ROM";
        return false;
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto index = static_cast<std::size_t>(indices[i]);
        if (index >= offsets.size() || written[index]) {
            error = std::string("QS300 MEG ") + label +
                    " offset map is duplicated or out of range";
            return false;
        }
        const auto raw = read_be16(rom, address + i * 2U);
        const auto code = bias_codes[index];
        std::uint16_t bias = 0U;
        if (code == 1U)
            bias = kOffsetBiasA;
        else if (code == 2U)
            bias = kOffsetBiasB;
        else if (code != 0U) {
            error = "QS300 MEG offset-bias table contains an unsupported code";
            return false;
        }
        // RAM 0x6001E4 retains the un-biased source word. The hardware
        // register image contains the value after H8 writer 0x27908 adds
        // the per-index bias. Keep both representations to prevent later
        // H8 effect expansion from using a biased hardware value as a base.
        raw_shadow[index] = raw;
        offsets[index] = static_cast<std::uint16_t>(raw + bias);
        written[index] = true;
    }
    return true;
}
} // namespace

bool Swp00MegFirmwareLoader::load_factory_voice(
    const FirmwareRomSet& firmware, std::uint8_t variation_type_msb,
    std::uint8_t variation_type_lsb, Swp00MegFirmwareImage& image,
    std::string& error) const {
    image = {};
    if (!firmware.ready()) {
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), variation_type_msb,
                                  variation_type_lsb, image, error);
}

bool Swp00MegFirmwareLoader::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom, std::uint8_t variation_type_msb,
    std::uint8_t variation_type_lsb, Swp00MegFirmwareImage& image,
    std::string& error) const {
    // Compatibility API: the caller only supplies the factory Variation
    // Type A bytes. Resolve the real power-on B/C selector state from the ROM
    // initialization blocks, rather than assuming B=1/C=1.
    Swp00H8MegSelectorResolver selector_resolver;
    if (!selector_resolver.load_normalized_subcpu(rom, error))
        return fail(image, error, error);
    Swp00MegRuntimeSelectors selectors{};
    if (!selector_resolver.resolve_power_on_defaults(0U, selectors, error))
        return fail(image, error, error);
    selectors.family_a = resolve_family_a_selector(
        rom, variation_type_msb, variation_type_lsb);
    const bool loaded = load_normalized_subcpu(rom, selectors, image, error);
    if (loaded) {
        image.variation_type_msb = variation_type_msb;
        image.variation_type_lsb = variation_type_lsb;
    }
    return loaded;
}

bool Swp00MegFirmwareLoader::load_factory_voice(
    const FirmwareRomSet& firmware,
    const Swp00MegRuntimeSelectors& selectors,
    Swp00MegFirmwareImage& image,
    std::string& error) const {
    image = {};
    if (!firmware.ready()) {
        error = "QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(), selectors, image, error);
}

bool Swp00MegFirmwareLoader::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,
    const Swp00MegRuntimeSelectors& selectors,
    Swp00MegFirmwareImage& image,
    std::string& error) const {
    image = {};
    error.clear();
    if (rom.size() != kRomBytes)
        return fail(image, error, "Normalized QS300 SubCPU ROM must be exactly 512 KiB");

    std::array<std::uint8_t, 128> a_constants_idx{};
    std::array<std::uint8_t, 128> a_offsets_idx{};
    std::array<std::uint8_t, 128> b_constants_idx{};
    std::array<std::uint8_t, 128> b_offsets_idx{};
    std::array<std::uint8_t, 128> c_constants_idx{};
    std::array<std::uint8_t, 128> c_offsets_idx{};
    std::array<std::uint8_t, 128> default_constants_idx{};

    if (!read_index_table(rom, kAConstantIndexTable, kAConstantCount, 192U,
                          a_constants_idx, error, "Family-A constant") ||
        !read_index_table(rom, kAOffsetIndexTable, kAOffsetCount, 64U,
                          a_offsets_idx, error, "Family-A offset") ||
        !read_index_table(rom, kBConstantIndexTable, kBConstantCount, 192U,
                          b_constants_idx, error, "Family-B constant") ||
        !read_index_table(rom, kBOffsetIndexTable, kBOffsetCount, 64U,
                          b_offsets_idx, error, "Family-B offset") ||
        !read_index_table(rom, kCConstantIndexTable, kCConstantCount, 192U,
                          c_constants_idx, error, "Family-C constant") ||
        !read_index_table(rom, kCOffsetIndexTable, kCOffsetCount, 64U,
                          c_offsets_idx, error, "Family-C offset") ||
        !read_index_table(rom, kDefaultConstantIndexTable, kDefaultConstantCount,
                          192U, default_constants_idx, error, "default constant"))
        return fail(image, error, error);

    if (!range_ok(rom.size(), kOffsetBiasTable, 64U) ||
        !range_ok(rom.size(), kDefaultConstantBase, kDefaultConstantCount * 2U) ||
        !range_ok(rom.size(), kSendAttenuationTable, 128U))
        return fail(image, error, "QS300 MEG profile lookup table is outside ROM");

    std::array<std::uint8_t, 64> bias_codes{};
    for (std::size_t i = 0; i < bias_codes.size(); ++i) {
        bias_codes[i] = rom[kOffsetBiasTable + i];
        if (bias_codes[i] > 2U)
            return fail(image, error, "QS300 MEG offset-bias code is unsupported");
    }

    const auto family_a_selector = selectors.family_a;
    const auto family_b_selector = selectors.family_b;
    const auto family_c_selector = selectors.family_c;
    const auto family_c_mode = selectors.family_c_mode;
    if (family_a_selector >= 45U || family_b_selector >= 28U ||
        family_c_selector >= 23U || family_c_mode > 3U)
        return fail(image, error, "QS300 runtime MEG selector is outside its H8 map");

    constexpr std::array<std::size_t,4> family_c_selector_maps{{
        0x38BEEU,0x38C05U,0x38C08U,0x38C11U
    }};
    constexpr std::array<std::size_t,4> family_c_record_bases{{
        0x70FE8U,0x71904U,0x71B80U,0x71ED0U
    }};
    constexpr std::array<std::size_t,4> family_c_auxiliary_bases{{
        0x726A2U,0x72982U,0x729E2U,0x72B02U
    }};
    const auto family_c_map = family_c_selector_maps[family_c_mode];
    if (!range_ok(rom.size(), kFamilyASelectorTable + family_a_selector, 1U) ||
        !range_ok(rom.size(), kFamilyBSelectorTable + family_b_selector, 1U) ||
        !range_ok(rom.size(), family_c_map + family_c_selector, 1U))
        return fail(image, error, "QS300 MEG selector table is outside ROM");

    const auto family_a_record = rom[kFamilyASelectorTable + family_a_selector];
    const auto family_b_record = rom[kFamilyBSelectorTable + family_b_selector];
    const auto family_c_record = rom[family_c_map + family_c_selector];
    // 0x38BD2 has 45 entries and returns Family-A record IDs 0..10.
    // 0x38BDF has 28 entries and returns Family-B record IDs 0..7.
    if (family_a_record > 10U || family_b_record > 7U)
        return fail(image, error, "QS300 MEG factory record selector is outside the H8 record map");

    const auto a_base = kFamilyARecordBase +
        static_cast<std::size_t>(family_a_record) * kARecordBytes;
    const auto b_base = kFamilyBRecordBase +
        static_cast<std::size_t>(family_b_record) * kBRecordBytes;
    const auto c_base = family_c_record_bases[family_c_mode] +
        static_cast<std::size_t>(family_c_record) * kCRecordBytes;
    if (!range_ok(rom.size(), a_base, kARecordBytes) ||
        !range_ok(rom.size(), b_base, kBRecordBytes) ||
        !range_ok(rom.size(), c_base, kCRecordBytes))
        return fail(image, error, "QS300 MEG factory record is outside ROM");

    std::array<std::uint16_t, 192> constants{};
    std::array<std::uint16_t, 64> offsets{};
    std::array<std::uint16_t, 64> raw_offset_shadow{};
    std::array<bool, 64> written_offsets{};

    // H8 profile initialization starts with the 23-word fallback constant set.
    if (!load_constants(rom, kDefaultConstantBase, kDefaultConstantCount,
                        default_constants_idx, constants, error, "default") ||
        !load_constants(rom, a_base, kAConstantCount, a_constants_idx,
                        constants, error, "Family-A") ||
        !load_offsets(rom, a_base + kAConstantCount * 2U, kAOffsetCount,
                      a_offsets_idx, bias_codes, offsets, raw_offset_shadow, written_offsets,
                      error, "Family-A") ||
        !load_constants(rom, b_base, kBConstantCount, b_constants_idx,
                        constants, error, "Family-B") ||
        !load_offsets(rom, b_base + kBConstantCount * 2U, kBOffsetCount,
                      b_offsets_idx, bias_codes, offsets, raw_offset_shadow, written_offsets,
                      error, "Family-B") ||
        !load_constants(rom, c_base, kCConstantCount, c_constants_idx,
                        constants, error, "Family-C") ||
        !load_offsets(rom, c_base + kCConstantCount * 2U, kCOffsetCount,
                      c_offsets_idx, bias_codes, offsets, raw_offset_shadow, written_offsets,
                      error, "Family-C"))
        return fail(image, error, error);

    if (std::find(written_offsets.begin(), written_offsets.end(), false) !=
        written_offsets.end())
        return fail(image, error, "QS300 MEG family maps do not cover all 64 offset words");

    // H8 post-pass 0x27B18 with R0=0x00FF normalizes three output-ramp words.
    constexpr std::size_t ramp_index_table = 0x730CCU;
    if (!range_ok(rom.size(), ramp_index_table, 3U))
        return fail(image, error, "QS300 MEG output-ramp index table is outside ROM");
    for (std::size_t i = 0; i < 3U; ++i) {
        const auto index = static_cast<std::size_t>(rom[ramp_index_table + i]);
        if (index >= constants.size())
            return fail(image, error, "QS300 MEG output-ramp index is invalid");
        constants[index] = static_cast<std::uint16_t>(0x0200U - constants[index]);
    }

    std::array<std::uint8_t, 128> send_curve{};
    for (std::size_t i = 0; i < send_curve.size(); ++i) {
        send_curve[i] = rom[kSendAttenuationTable + i];
        if (i != 0U && send_curve[i] > send_curve[i - 1U])
            return fail(image, error, "QS300 AWM2 wet-send curve is not monotonic");
    }
    if (send_curve.front() != 0xFFU || send_curve.back() != 0U)
        return fail(image, error, "QS300 AWM2 wet-send curve endpoints are invalid");

    // H8 0x203F8 also copies three selector-dependent 16-word auxiliary
    // records into RAM 0x600264/0x600284/0x6002A4. Preserve their raw ROM
    // words; the later effect dispatcher expands these into final parameters.
    const auto a_parameter_base = kFamilyAParameterBase +
        static_cast<std::size_t>(family_a_selector) * 0x20U;
    const auto b_parameter_base = kFamilyBParameterBase +
        static_cast<std::size_t>(family_b_selector) * 0x20U;
    const auto c_parameter_base = family_c_auxiliary_bases[family_c_mode] +
        static_cast<std::size_t>(family_c_selector) * 0x20U;
    if (!range_ok(rom.size(), a_parameter_base, 0x20U) ||
        !range_ok(rom.size(), b_parameter_base, 0x20U) ||
        !range_ok(rom.size(), c_parameter_base, 0x20U) ||
        !range_ok(rom.size(), kFamilyAEffectSelector0, 8U))
        return fail(image, error, "QS300 MEG auxiliary parameter record is outside ROM");

    for (std::size_t i = 0; i < 16U; ++i) {
        image.auxiliary.family_a[i] = read_be16(rom, a_parameter_base + i * 2U);
        image.auxiliary.family_b[i] = read_be16(rom, b_parameter_base + i * 2U);
        image.auxiliary.family_c[i] = read_be16(rom, c_parameter_base + i * 2U);
    }
    const auto selector_index = static_cast<std::size_t>(family_a_selector & 0x07U);
    image.auxiliary.family_a_effect_selector_0 =
        rom[kFamilyAEffectSelector0 + selector_index];
    image.auxiliary.family_a_effect_selector_1 =
        rom[kFamilyAEffectSelector1 + selector_index];

    // Power-on init sets both mode bytes to zero before calling H8 0x27F7A.
    // H8 0x27F7A writes (RAM 0x600042 << 1) | (RAM 0x60004C << 6).
    const auto meg_control = static_cast<std::uint8_t>(
        (static_cast<std::uint16_t>(selectors.meg_control_600042) << 1U) |
        (static_cast<std::uint16_t>(family_c_mode) << 6U));
    image.registers.load_words(offsets, constants, meg_control);
    image.offset_shadow = raw_offset_shadow;
    image.send_attenuation = send_curve;
    image.family_a_selector = family_a_selector;
    image.family_b_selector = family_b_selector;
    // Power-on H8 initialization at 0x15A8A sets the independent
    // Family-B algorithm mode (RAM 0x60004E) to one. The ROM-selected
    // Family-B profile selector can be a different value (factory default 3).
    image.family_b_mode = 1U;
    image.family_c_selector = family_c_selector;
    image.family_c_mode = family_c_mode;
    image.family_a_record = family_a_record;
    image.family_b_record = family_b_record;
    image.family_c_record = family_c_record;
    image.ready = true;
    return true;
}

} // namespace qs300
