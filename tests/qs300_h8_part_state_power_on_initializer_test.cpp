#include "qs300/swp00_h8_part_state_power_on_initializer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 PartState power-on initializer test failed at line %d\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(condition) require_at((condition),__LINE__)

template<std::size_t N>
void copy(std::vector<std::uint8_t>& rom,std::size_t address,
          const std::array<std::uint8_t,N>& bytes) {
    std::copy(bytes.begin(),bytes.end(),rom.begin()+static_cast<std::ptrdiff_t>(address));
}
} // namespace

int main() {
    using namespace qs300;
    constexpr std::size_t kRomBytes=0x80000U;
    std::vector<std::uint8_t> rom(kRomBytes,0U);

    constexpr std::array<std::uint8_t,8U> startup{{
        0x5EU,0x00U,0x9BU,0x8AU,0x5EU,0x00U,0xBDU,0xC4U
    }};
    constexpr std::array<std::uint8_t,6U> reset_sidecar{{
        0x7AU,0x14U,0x00U,0x60U,0xFDU,0xCAU
    }};
    constexpr std::array<std::uint8_t,6U> reset_state{{
        0x7AU,0x00U,0x00U,0x60U,0xC5U,0xAEU
    }};
    constexpr std::array<std::uint8_t,6U> reset_stride{{
        0x7AU,0x10U,0x00U,0x00U,0x01U,0x20U
    }};
    constexpr std::array<std::uint8_t,6U> init_state{{
        0x7AU,0x05U,0x00U,0x60U,0xC5U,0xAEU
    }};
    constexpr std::array<std::uint8_t,6U> init_stride{{
        0x7AU,0x15U,0x00U,0x00U,0x01U,0x20U
    }};
    constexpr std::array<std::uint8_t,12U> init_loop{{
        0x6FU,0x65U,0xFFU,0xEEU,0x79U,0x25U,
        0x00U,0x20U,0x58U,0xD0U,0xFFU,0x46U
    }};
    constexpr std::array<std::uint8_t,6U> sidecar_base{{
        0x7AU,0x05U,0x00U,0x60U,0xFDU,0xCAU
    }};
    constexpr std::array<std::uint8_t,6U> sidecar_stride{{
        0x7AU,0x15U,0x00U,0x00U,0x00U,0x9AU
    }};
    constexpr std::array<std::uint8_t,18U> mirror_611578{{
        0x6FU,0x65U,0xFFU,0xEEU,0x17U,0xF5U,
        0x6EU,0x6CU,0xFFU,0xEFU,0x78U,0x50U,
        0x6AU,0xACU,0x00U,0x61U,0x15U,0x78U
    }};
    constexpr std::array<std::uint8_t,12U> mirror_611F7B{{
        0x6EU,0x6CU,0xFFU,0xEFU,0x78U,0x50U,
        0x6AU,0xACU,0x00U,0x61U,0x1FU,0x7BU
    }};
    copy(rom,0x246U,startup);
    copy(rom,0x9B9EU,reset_sidecar);
    copy(rom,0x9BBEU,reset_state);
    copy(rom,0x9BDEU,reset_stride);
    copy(rom,0xBDD4U,init_state);
    copy(rom,0xBE82U,init_stride);
    copy(rom,0xBE98U,init_loop);
    copy(rom,0xBEBCU,sidecar_base);
    copy(rom,0xBFD6U,sidecar_stride);
    copy(rom,0xBFACU,mirror_611578);
    copy(rom,0xBFC4U,mirror_611F7B);

    Swp00H8PartStatePowerOnInitializer initializer;
    std::string error;
    REQUIRE(initializer.load_normalized_subcpu(rom,error));
    REQUIRE(initializer.ready());

    Swp00H8PartStateSnapshot baseline{};
    baseline.ready=true;
    for(std::size_t slot=0;slot<baseline.records.size();++slot)
        baseline.records[slot].fill(0xA5U);

    Swp00H8PartStatePowerOnImage image{};
    REQUIRE(initializer.initialize(baseline,image,error));
    REQUIRE(image.part_state.ready);
    REQUIRE(image.part_state.records.size()==32U);

    for(std::size_t slot=0;slot<32U;++slot) {
        const auto& r=image.part_state.records[slot];
        REQUIRE(r[0xE2U]==0U && r[0xE1U]==0U && r[0xDEU]==0U);
        REQUIRE(r[0xD0U]==0U && r[0xD4U]==0U && r[0xD2U]==0U);
        REQUIRE(r[0xD1U]==0U && r[0xCFU]==0U && r[0xCEU]==0U);
        REQUIRE(r[0xD3U]==0x3CU);
        REQUIRE(r[0xE5U]==0xFFU && r[0xE4U]==0xFFU);
        REQUIRE(r[0xE0U]==0xFFU && r[0xDFU]==0xFFU);
        REQUIRE(r[0xFCU]==0U && r[0xFDU]==0U);
        REQUIRE(r[0xFEU]==0U && r[0xFFU]==0U);
        REQUIRE(r[0x100U]==0U && r[0x101U]==0U);
        REQUIRE(r[0x104U]==0U && r[0x105U]==0U);
        REQUIRE(r[0x106U]==0U);
        // H8 0x9B8A/0xBDC4 do not assign these runtime effect/routing bytes.
        REQUIRE(r[0x11U]==0xA5U && r[0x12U]==0xA5U);
        REQUIRE(r[0x13U]==0xA5U && r[0x14U]==0xA5U);
        REQUIRE(r[0xE3U]==0xA5U && r[0x10DU]==0xA5U);
        REQUIRE(r[0x11FU]==0xA5U);
    }

    for(std::size_t slot=0;slot<32U;++slot) {
        const auto& r=image.auxiliary.records[slot];
        REQUIRE(r[0x94U]==0xFFU && r[0x93U]==0xFFU && r[0x92U]==0xFFU);
        REQUIRE(r[0x45U]==0xFFU);
        REQUIRE(r[0x6FU]==0xFFU && r[0x6EU]==0xFFU);
        REQUIRE(r[0x7CU]==0x3CU && r[0x7BU]==0x3CU);
        REQUIRE(r[0x80U]==0U && r[0x7EU]==0U && r[0x7DU]==0U);
        REQUIRE(r[0x79U]==0U && r[0x78U]==0U && r[0x77U]==0U);
        REQUIRE(r[0x76U]==0U && r[0x75U]==0U && r[0x74U]==0U);
        REQUIRE(r[0x73U]==0U && r[0x71U]==0U && r[0x70U]==0U);
        REQUIRE(image.auxiliary.mirror_611578[slot]==0x3CU);
        REQUIRE(image.auxiliary.mirror_611F7B[slot]==0x3CU);
    }
    REQUIRE(image.auxiliary.ram_611598==0xFFU);
    REQUIRE(image.auxiliary.ram_611599==0U);
    REQUIRE(image.auxiliary.ram_61159A==0x20U);
    REQUIRE(image.auxiliary.ram_6115E3==0U);
    REQUIRE(image.auxiliary.ram_6115E5==1U);
    REQUIRE(image.auxiliary.ram_6115DE==0xFFU);
    REQUIRE(image.auxiliary.ram_611D7F==0U);
    REQUIRE(image.auxiliary.ram_611F9B==0U);

    auto incomplete=baseline;
    incomplete.ready=false;
    REQUIRE(!initializer.initialize(incomplete,image,error));
    REQUIRE(!error.empty());

    auto altered_rom=rom;
    altered_rom[0xBE98U]^=0x01U;
    Swp00H8PartStatePowerOnInitializer invalid;
    REQUIRE(!invalid.load_normalized_subcpu(altered_rom,error));
    REQUIRE(!invalid.ready());

    return EXIT_SUCCESS;
}
