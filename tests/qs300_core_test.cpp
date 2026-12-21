#include "qs300/crc32.hpp"
#include "qs300/bundle.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

int main() {
    const std::string known = "123456789";
    const auto actual = qs300::crc32(std::string_view(known));
    if (actual != 0xCBF43926U) {
        std::cerr << "CRC32 known-vector test failed: " << qs300::hex32(actual) << '\n';
        return EXIT_FAILURE;
    }
    if (qs300::hex32(0x4261C0BCU) != "0x4261C0BC") {
        std::cerr << "hex formatting test failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "QS300 core tests passed\n";
    return EXIT_SUCCESS;
}
