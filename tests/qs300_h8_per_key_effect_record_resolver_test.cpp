#include "qs300/swp00_h8_per_key_effect_record_resolver.hpp"

#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

namespace {
void require_at(bool condition,int line) {
    if(!condition) {
        std::fprintf(stderr,"QS300 per-key effect record resolver test failed at line %d\n",line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(x) require_at((x),__LINE__)
}

int main() {
    using namespace qs300;
    Swp00H8NoteRecordInput input{};
    input.alternate_key=60U;
    input.normalized_midi_key=60U;
    input.per_key_record_table=0x0060E9BEU;

    Swp00H8NoteRecordResult selected{};
    selected.primary_record_found=true;
    selected.secondary_pointer_kind=Swp00H8RecordPointerKind::PerKeyRecordTable;
    selected.secondary_record_address=0x0060ECAEU; // 60E9BE + (60-13)*0x10

    Swp00H8PerKeyEffectRecordMemorySnapshot memory{};
    memory.base_address=0x0060E9BEU;
    memory.ready=true;
    memory.records[47U][0]=0xA0U;
    memory.records[47U][5]=17U;
    memory.records[47U][6]=29U;
    memory.records[47U][7]=0U;

    Swp00H8PerKeyEffectRecordResolver resolver;
    Swp00H8PerKeyEffectRecordSelection result{};
    std::string error;
    REQUIRE(resolver.resolve(input,selected,memory,result,error));
    REQUIRE(result.resolved && result.record_index==47U);
    REQUIRE(result.address==0x0060ECAEU);
    REQUIRE(result.prefix[0]==0xA0U);
    REQUIRE(result.prefix[5]==17U && result.prefix[6]==29U && result.prefix[7]==0U);

    // The range gate uses alternate_key, while the record offset uses the
    // separate normalized key 0x611564.
    input.alternate_key=13U;
    input.normalized_midi_key=91U;
    selected.secondary_record_address=0x0060EE9EU;
    memory.records[78U][5]=41U;
    memory.records[78U][6]=42U;
    memory.records[78U][7]=43U;
    REQUIRE(resolver.resolve(input,selected,memory,result,error));
    REQUIRE(result.record_index==78U && result.address==0x0060EE9EU);
    REQUIRE(result.prefix[5]==41U && result.prefix[6]==42U && result.prefix[7]==43U);

    auto wrong_base=memory;
    wrong_base.base_address=0x0060EEBEU;
    REQUIRE(!resolver.resolve(input,selected,wrong_base,result,error));
    REQUIRE(!error.empty() && !result.resolved);

    auto unavailable=memory;
    unavailable.ready=false;
    REQUIRE(!resolver.resolve(input,selected,unavailable,result,error));

    auto wrong_address=selected;
    wrong_address.secondary_record_address++;
    REQUIRE(!resolver.resolve(input,wrong_address,memory,result,error));

    auto wrong_pointer=selected;
    wrong_pointer.secondary_pointer_kind=Swp00H8RecordPointerKind::PrimaryNoteMapRecord;
    REQUIRE(!resolver.resolve(input,wrong_pointer,memory,result,error));

    input.alternate_key=92U;
    REQUIRE(!resolver.resolve(input,selected,memory,result,error));

    // Capture one selected object from an explicit 24-bit RAM address-space
    // image. The pointer selects block 2; every byte in all 80 records must
    // be copied without changing the address or the record stride.
    std::vector<std::uint8_t> ram(
        Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectCount*
        Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride,0U);
    for(std::size_t i=0;i<ram.size();++i)
        ram[i]=static_cast<std::uint8_t>((i*13U+7U)&0xFFU);
    const auto selected_base=static_cast<std::uint32_t>(
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress+
        2U*Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride);
    Swp00H8PerKeyEffectRecordMemorySnapshot captured{};
    REQUIRE(resolver.capture(ram.data(),ram.size(),
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress,
        selected_base,captured,error));
    REQUIRE(captured.ready && captured.base_address==selected_base);
    REQUIRE(captured.records[0U][0U]==ram[2U*0x500U]);
    REQUIRE(captured.records[0U][15U]==ram[2U*0x500U+15U]);
    REQUIRE(captured.records[47U][5U]==ram[2U*0x500U+47U*0x10U+5U]);
    REQUIRE(captured.records[79U][15U]==ram[3U*0x500U-1U]);

    // Truncated or misaligned captures are rejected and leave no partial
    // snapshot marked ready.
    Swp00H8PerKeyEffectRecordMemorySnapshot rejected{};
    REQUIRE(!resolver.capture(ram.data(),
        2U*Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride+
            Swp00H8PerKeyEffectRecordMemorySnapshot::kObjectStride-1U,
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress,
        selected_base,rejected,error));
    REQUIRE(!rejected.ready && !error.empty());
    REQUIRE(!resolver.capture(ram.data(),ram.size(),
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress,
        selected_base+1U,rejected,error));
    REQUIRE(!rejected.ready);
    REQUIRE(!resolver.capture(nullptr,ram.size(),
        Swp00H8PerKeyEffectRecordMemorySnapshot::kPoolBaseAddress,
        selected_base,rejected,error));
    return EXIT_SUCCESS;
}
