#include "qs300/swp00_meg_processor.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {
void require_at(bool condition, int line) {
    if (!condition) {
        std::fprintf(stderr, "QS300 MEG processor test failed at line %d\n", line);
        std::exit(EXIT_FAILURE);
    }
}
#define REQUIRE(condition) require_at((condition), __LINE__)

void write_word(qs300::Swp00MegRegisterFile& registers,
                std::uint16_t address, std::uint16_t value) {
    REQUIRE(registers.write_byte(address, static_cast<std::uint8_t>(value >> 8U)));
    REQUIRE(registers.write_byte(static_cast<std::uint16_t>(address + 1U),
                                 static_cast<std::uint8_t>(value & 0x00FFU)));
}
}

int main() {
    qs300::Swp00MegRegisterFile initial;
    // MEG dry-left uses constant 0xBE; dry-right uses constant 0x01.
    write_word(initial, 0x200U + 0xBEU * 2U, 0x0100U);
    write_word(initial, 0x200U + 0x01U * 2U, 0x0100U);

    qs300::Swp00MegProcessor live;
    qs300::Swp00MegProcessor control;
    REQUIRE(live.load_registers(initial));
    REQUIRE(control.load_registers(initial));
    REQUIRE(live.configured() && control.configured());

    qs300::Swp00ChannelBus input{};
    input.dry_left = 32768;
    input.dry_right = 16384;
    const auto before = live.process(input);
    REQUIRE(before.left != 0);
    REQUIRE(before.right != 0);

    // An identical mid-stream update must be observationally identical to
    // leaving the running processor untouched; no state reset is permitted.
    REQUIRE(live.update_registers(initial));
    for (int i = 0; i < 12; ++i) {
        const auto a = live.process(input);
        const auto b = control.process(input);
        REQUIRE(a.left == b.left);
        REQUIRE(a.right == b.right);
    }

    // A live constant update changes the next output sample without requiring
    // a reset/reload of the processor.
    auto changed = initial;
    write_word(changed, 0x200U + 0xBEU * 2U, 0x0200U);
    REQUIRE(live.update_registers(changed));
    const auto after = live.process(input);
    REQUIRE(after.left != control.process(input).left);
    REQUIRE(live.configured());

    return EXIT_SUCCESS;
}
