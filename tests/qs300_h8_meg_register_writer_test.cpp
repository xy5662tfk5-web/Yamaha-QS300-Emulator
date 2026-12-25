#include "qs300/swp00_h8_meg_register_writer.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

namespace {
void require_at(bool condition, int line) {
    if (!condition) {
        std::fprintf(stderr, "H8 MEG register writer test failed at line %d\n", line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(condition) require_at((condition), __LINE__)
} // namespace

int main() {
    using qs300::Swp00H8MegRegisterWriter;
    using qs300::Swp00H8MegRegisterWriteResult;
    using qs300::Swp00MegRegisterFile;

    std::vector<std::uint8_t> rom(0x80000U, 0U);
    constexpr std::array<std::uint8_t,64U> auditedBias{{
        0U,0U,0U,0U,0U,0U,0U,0U,0U,1U,1U,0U,0U,0U,1U,1U,
        0U,0U,0U,1U,1U,0U,1U,0U,0U,1U,1U,1U,0U,0U,0U,0U,
        0U,0U,0U,0U,2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,
        2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,2U,0U
    }};
    for (std::size_t i=0;i<auditedBias.size();++i)
        rom[Swp00H8MegRegisterWriter::kOffsetBiasTableAddress+i]=auditedBias[i];

    Swp00H8MegRegisterWriter writer;
    std::string error;
    REQUIRE(!writer.ready());
    REQUIRE(writer.load_normalized_subcpu(rom, error));
    REQUIRE(writer.ready());
    REQUIRE(writer.offset_bias_table() == auditedBias);
    REQUIRE(writer.offset_bias_table()[9U] == 1U);
    REQUIRE(writer.offset_bias_table()[36U] == 2U);
    REQUIRE(writer.offset_bias_table()[63U] == 0U);

    Swp00MegRegisterFile registers;
    registers.reset();
    std::array<std::uint16_t, Swp00MegRegisterFile::kConstantRegisterCount> constants{};
    constants[3U] = 0x1234U;
    constants[170U] = 0xBEEFU;
    const std::array<std::uint8_t,2U> constantMap{{3U,170U}};
    Swp00H8MegRegisterWriteResult result{};

    REQUIRE(writer.write_constant_batch(constantMap.data(), constantMap.size(),
                                        constants, 1U, registers, result, error));
    REQUIRE(result.skipped_by_update_guard);
    REQUIRE(result.words_written == 0U);
    std::uint16_t word = 0U;
    REQUIRE(registers.read_constant_word(3U, word) && word == 0U);

    REQUIRE(writer.write_constant_batch(constantMap.data(), constantMap.size(),
                                        constants, 0U, registers, result, error));
    REQUIRE(!result.skipped_by_update_guard);
    REQUIRE(result.words_written == 2U);
    REQUIRE(registers.read_constant_word(3U, word) && word == 0x1234U);
    REQUIRE(registers.read_constant_word(170U, word) && word == 0xBEEFU);

    constants[6U] = 0x4567U;
    const std::array<std::uint8_t,1U> conditionalMap{{6U}};
    REQUIRE(writer.write_conditional_constant_batch(
        conditionalMap.data(),conditionalMap.size(),constants,0U,1U,
        registers,result,error));
    REQUIRE(result.skipped_by_update_guard && result.words_written==0U);
    REQUIRE(registers.read_constant_word(6U,word) && word==0U);
    REQUIRE(writer.write_conditional_constant_batch(
        conditionalMap.data(),conditionalMap.size(),constants,1U,0U,
        registers,result,error));
    REQUIRE(result.skipped_by_update_guard && result.words_written==0U);
    REQUIRE(registers.read_constant_word(6U,word) && word==0U);
    REQUIRE(writer.write_conditional_constant_batch(
        conditionalMap.data(),conditionalMap.size(),constants,0U,0U,
        registers,result,error));
    REQUIRE(!result.skipped_by_update_guard && result.words_written==1U);
    REQUIRE(registers.read_constant_word(6U,word) && word==0x4567U);

    std::array<std::uint16_t, Swp00MegRegisterFile::kOffsetRegisterCount> offsets{};
    offsets[9U] = 0x0100U;
    offsets[36U] = 0x0200U;
    offsets[0U] = 0x0300U;
    const std::array<std::uint8_t,3U> offsetMap{{9U,36U,0U}};
    REQUIRE(writer.write_offset_batch(offsetMap.data(), offsetMap.size(),
                                      offsets, 0x0010U, 0x0020U, 0U,
                                      registers, result, error));
    REQUIRE(result.words_written == 3U);
    REQUIRE(registers.read_offset_word(9U, word) && word == 0x0110U);
    REQUIRE(registers.read_offset_word(36U, word) && word == 0x0220U);
    REQUIRE(registers.read_offset_word(0U, word) && word == 0x0300U);

    REQUIRE(writer.write_offset_batch(offsetMap.data(), offsetMap.size(),
                                      offsets, 0x0010U, 0x0020U, 1U,
                                      registers, result, error));
    REQUIRE(result.skipped_by_update_guard && result.words_written == 0U);
    REQUIRE(registers.read_offset_word(9U, word) && word == 0x0110U);

    const std::array<std::uint8_t,1U> invalidConstant{{192U}};
    REQUIRE(!writer.write_constant_batch(invalidConstant.data(), invalidConstant.size(),
                                         constants, 0U, registers, result, error));
    REQUIRE(!error.empty());
    const std::array<std::uint8_t,1U> invalidOffset{{64U}};
    REQUIRE(!writer.write_offset_batch(invalidOffset.data(), invalidOffset.size(),
                                       offsets, 0U, 0U, 0U,
                                       registers, result, error));
    REQUIRE(!error.empty());

    auto malformed = rom;
    malformed[Swp00H8MegRegisterWriter::kOffsetBiasTableAddress + 4U] = 3U;
    Swp00H8MegRegisterWriter rejected;
    REQUIRE(!rejected.load_normalized_subcpu(malformed, error));
    REQUIRE(!rejected.ready() && !error.empty());
    return EXIT_SUCCESS;
}
