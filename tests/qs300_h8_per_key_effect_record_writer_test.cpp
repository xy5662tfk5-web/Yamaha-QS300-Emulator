#include "qs300/swp00_h8_per_key_effect_record_writer.hpp"

#include <cstdlib>
#include <cstdio>
#include <string>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 per-key effect record writer test failed at line %d\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(x) require_at((x),__LINE__)
}

int main() {
    using namespace qs300;
    Swp00H8PerKeyEffectRecordWriter::PartStateRecord part{};
    part[0x07U]=2U;
    part[0xC2U]=0x00U; part[0xC3U]=0x60U;
    part[0xC4U]=0xE9U; part[0xC5U]=0xBEU;

    Swp00H8PerKeyEffectRecordMemorySnapshot memory{};
    memory.base_address=Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress;
    memory.ready=true;

    Swp00H8PerKeyEffectRecordWriter writer;
    Swp00H8PerKeyEffectRecordWriteResult result{};
    std::string error;
    constexpr std::uint8_t key=60U;
    constexpr std::size_t index=47U;
    constexpr std::uint32_t address=0x0060ECAEU;

    REQUIRE(writer.write(part,memory,Swp00H8PerKeyEffectSend::Reverb,
        static_cast<std::uint16_t>((0x11U<<8U)|key),result,error));
    REQUIRE(result.written && result.record_index==index && result.record_address==address);
    REQUIRE(result.value==0x11U && memory.records[index][5U]==0x11U);
    REQUIRE(result.part_state_reverb_mirror_written && part[0xEEU]==0x11U);

    REQUIRE(writer.write(part,memory,Swp00H8PerKeyEffectSend::Chorus,
        static_cast<std::uint16_t>((0x1DU<<8U)|key),result,error));
    REQUIRE(result.written && !result.part_state_reverb_mirror_written);
    REQUIRE(memory.records[index][6U]==0x1DU && part[0xEEU]==0x11U);

    REQUIRE(writer.write(part,memory,Swp00H8PerKeyEffectSend::Variation,
        static_cast<std::uint16_t>((0x0CU<<8U)|key),result,error));
    REQUIRE(result.written && memory.records[index][7U]==0x0CU);

    const auto previous=memory.records[index];
    part[0x07U]=0U;
    REQUIRE(writer.write(part,memory,Swp00H8PerKeyEffectSend::Variation,
        static_cast<std::uint16_t>((0x55U<<8U)|key),result,error));
    REQUIRE(result.skipped_by_part_flag && !result.written);
    REQUIRE(memory.records[index]==previous);

    part[0x07U]=2U;
    REQUIRE(writer.write(part,memory,Swp00H8PerKeyEffectSend::Reverb,
        static_cast<std::uint16_t>((0x66U<<8U)|92U),result,error));
    REQUIRE(result.skipped_by_key_range && !result.written);
    REQUIRE(memory.records[index]==previous);

    auto wrong_memory=memory;
    wrong_memory.base_address+=Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride;
    REQUIRE(!writer.write(part,wrong_memory,Swp00H8PerKeyEffectSend::Reverb,
        static_cast<std::uint16_t>((0x21U<<8U)|key),result,error));
    REQUIRE(!error.empty() && !result.written);

    auto unavailable=memory;
    unavailable.ready=false;
    REQUIRE(!writer.write(part,unavailable,Swp00H8PerKeyEffectSend::Reverb,
        static_cast<std::uint16_t>((0x21U<<8U)|key),result,error));
    return EXIT_SUCCESS;
}
