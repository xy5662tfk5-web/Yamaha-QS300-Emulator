#include "qs300/swp00_h8_part_state_power_on_initializer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace qs300 {
namespace {

bool range_ok(std::size_t size,std::size_t address,std::size_t length) noexcept {
    return address<=size && length<=size-address;
}

bool matches(const std::vector<std::uint8_t>& rom,std::size_t address,
             const std::uint8_t* bytes,std::size_t count) noexcept {
    return range_ok(rom.size(),address,count) &&
        std::equal(bytes,bytes+count,rom.begin()+static_cast<std::ptrdiff_t>(address));
}

template<std::size_t N>
bool matches(const std::vector<std::uint8_t>& rom,std::size_t address,
             const std::array<std::uint8_t,N>& bytes) noexcept {
    return matches(rom,address,bytes.data(),bytes.size());
}

constexpr std::array<std::uint8_t,8U> kStartupCalls{{
    0x5EU,0x00U,0x9BU,0x8AU,0x5EU,0x00U,0xBDU,0xC4U
}};
constexpr std::array<std::uint8_t,6U> kResetSidecarBase{{
    0x7AU,0x14U,0x00U,0x60U,0xFDU,0xCAU
}};
constexpr std::array<std::uint8_t,6U> kResetPartStateBase{{
    0x7AU,0x00U,0x00U,0x60U,0xC5U,0xAEU
}};
constexpr std::array<std::uint8_t,6U> kResetPartStateStride{{
    0x7AU,0x10U,0x00U,0x00U,0x01U,0x20U
}};
constexpr std::array<std::uint8_t,6U> kInitPartStateBase{{
    0x7AU,0x05U,0x00U,0x60U,0xC5U,0xAEU
}};
constexpr std::array<std::uint8_t,6U> kInitPartStateStride{{
    0x7AU,0x15U,0x00U,0x00U,0x01U,0x20U
}};
constexpr std::array<std::uint8_t,12U> kInitPartStateLoop{{
    0x6FU,0x65U,0xFFU,0xEEU,0x79U,0x25U,
    0x00U,0x20U,0x58U,0xD0U,0xFFU,0x46U
}};
constexpr std::array<std::uint8_t,6U> kInitSecondaryBase{{
    0x7AU,0x05U,0x00U,0x60U,0xFDU,0xCAU
}};
constexpr std::array<std::uint8_t,6U> kInitSecondaryStride{{
    0x7AU,0x15U,0x00U,0x00U,0x00U,0x9AU
}};
constexpr std::array<std::uint8_t,18U> kInitMirror611578{{
    0x6FU,0x65U,0xFFU,0xEEU,0x17U,0xF5U,
    0x6EU,0x6CU,0xFFU,0xEFU,0x78U,0x50U,
    0x6AU,0xACU,0x00U,0x61U,0x15U,0x78U
}};
constexpr std::array<std::uint8_t,12U> kInitMirror611F7B{{
    0x6EU,0x6CU,0xFFU,0xEFU,0x78U,0x50U,
    0x6AU,0xACU,0x00U,0x61U,0x1FU,0x7BU
}};

void write_zero_word(Swp00H8PartStateSnapshot::Record& record,
                     std::size_t offset) noexcept {
    record[offset]=0U;
    record[offset+1U]=0U;
}

} // namespace

bool Swp00H8PartStatePowerOnInitializer::load(
    const FirmwareRomSet& firmware,std::string& error) {
    if(!firmware.ready()) {
        clear();
        error="QS300 firmware ROM set is not loaded and verified";
        return false;
    }
    return load_normalized_subcpu(firmware.sub_cpu_rom(),error);
}

bool Swp00H8PartStatePowerOnInitializer::load_normalized_subcpu(
    const std::vector<std::uint8_t>& rom,std::string& error) {
    clear();
    error.clear();
    constexpr std::size_t kSubCpuRomBytes=0x80000U;
    if(rom.size()!=kSubCpuRomBytes) {
        error="QS300 H8 PartState initializer requires a 512 KiB normalized SubCPU ROM";
        return false;
    }

    // Startup at 0x246 calls reset routine 0x9B8A, then initializer 0xBDC4.
    // Validate the actual loop bases/strides and the per-slot mirror writes,
    // so the host model cannot silently run on a different firmware layout.
    const bool valid=
        matches(rom,0x246U,kStartupCalls) &&
        matches(rom,0x9B9EU,kResetSidecarBase) &&
        matches(rom,0x9BBEU,kResetPartStateBase) &&
        matches(rom,0x9BDEU,kResetPartStateStride) &&
        matches(rom,0xBDD4U,kInitPartStateBase) &&
        matches(rom,0xBE82U,kInitPartStateStride) &&
        matches(rom,0xBE98U,kInitPartStateLoop) &&
        matches(rom,0xBEBCU,kInitSecondaryBase) &&
        matches(rom,0xBFD6U,kInitSecondaryStride) &&
        matches(rom,0xBFACU,kInitMirror611578) &&
        matches(rom,0xBFC4U,kInitMirror611F7B);
    if(!valid) {
        error="QS300 H8 PartState power-on routine signatures do not match SubCPU ROM";
        return false;
    }

    m_ready=true;
    return true;
}

void Swp00H8PartStatePowerOnInitializer::clear() noexcept {
    m_ready=false;
}

bool Swp00H8PartStatePowerOnInitializer::initialize(
    const Swp00H8PartStateSnapshot& baseline,
    Swp00H8PartStatePowerOnImage& image,
    std::string& error) const noexcept {
    image={};
    error.clear();
    if(!m_ready) {
        error="QS300 H8 PartState power-on initializer is not loaded from SubCPU ROM";
        return false;
    }
    if(!baseline.ready) {
        error="QS300 H8 PartState power-on initializer requires a baseline 32-slot RAM snapshot";
        return false;
    }

    image.part_state=baseline;
    image.auxiliary={};

    // H8 0x9B8A clears these five words/bytes in every PartState record.
    // It does not clear the complete 0x120-byte record.
    for(auto& record:image.part_state.records) {
        record[0x106U]=0U;
        write_zero_word(record,0x104U);
        write_zero_word(record,0x100U);
        write_zero_word(record,0x0FEU);
        write_zero_word(record,0x0FCU);
    }

    // H8 0xBDC4 walks all 32 PartState records with stride 0x120 and writes
    // these exact fields. Unlisted bytes are retained from the baseline.
    for(auto& record:image.part_state.records) {
        constexpr std::array<std::size_t,9U> zero_bytes{{
            0xE2U,0xE1U,0xDEU,0xD0U,0xD4U,0xD2U,0xD1U,0xCFU,0xCEU
        }};
        for(const auto offset:zero_bytes) record[offset]=0U;
        record[0xD3U]=0x3CU;
        record[0xE5U]=0xFFU;
        record[0xE4U]=0xFFU;
        record[0xE0U]=0xFFU;
        record[0xDFU]=0xFFU;
    }

    // H8 0x9B8A clears all 0x9A bytes in each secondary sidecar record,
    // then 0xBDC4 sets the listed sentinels and mirrors 0x3C to global arrays.
    for(auto& record:image.auxiliary.records) {
        record.fill(0U);
        record[0x94U]=0xFFU;
        record[0x93U]=0xFFU;
        record[0x92U]=0xFFU;
        record[0x45U]=0xFFU;
        record[0x6FU]=0xFFU;
        record[0x6EU]=0xFFU;
        record[0x7CU]=0x3CU;
        record[0x7BU]=0x3CU;
    }
    image.auxiliary.mirror_611578.fill(0x3CU);
    image.auxiliary.mirror_611F7B.fill(0x3CU);

    // Explicit global RAM assignments from 0x9B8A and 0xBDC4.
    image.auxiliary.ram_611598=0xFFU;
    image.auxiliary.ram_611599=0U;
    image.auxiliary.ram_61159A=0x20U;
    image.auxiliary.ram_6115E3=0U;
    image.auxiliary.ram_6115E5=1U;
    image.auxiliary.ram_6115DE=0xFFU;
    image.auxiliary.ram_611D7F=0U;
    image.auxiliary.ram_611F9B=0U;

    image.part_state.ready=true;
    return true;
}

} // namespace qs300
