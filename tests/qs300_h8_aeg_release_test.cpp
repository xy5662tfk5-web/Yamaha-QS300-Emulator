#include "qs300/swp00_h8_aeg_release.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {
constexpr std::size_t kRomBytes = 0x80000U;
constexpr std::size_t kReleaseTable = 0x3A302U;
constexpr std::size_t kSelectorIndex = 0x3A6EAU;

bool require(bool condition, const char* message) {
    if (!condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

std::vector<std::uint8_t> make_rom() {
    std::vector<std::uint8_t> rom(kRomBytes,0U);
    for (std::size_t i=0;i<0x40U;++i)
        rom[kReleaseTable+i]=static_cast<std::uint8_t>(63U-i);
    for (std::size_t i=0;i<0x80U;++i)
        rom[kSelectorIndex+i]=1U;
    rom[kSelectorIndex+7U]=3U;
    rom[kSelectorIndex+5U]=4U;
    return rom;
}
}

int main() {
    auto rom=make_rom();
    qs300::Swp00H8AegReleaseResolver resolver;
    std::string error;
    if (!require(resolver.load_normalized_sub_cpu(rom,error),
                 "load synthetic normalized SubCPU and lookup tables"))
        return 1;

    // Positive context branch: selector index 3 + context delta 5 -> table[8]=55.
    // Key scaling is +2 (Element rate 0x48, center 60, key 64).
    qs300::FactoryVoiceElement positive{};
    positive.aeg_rate_scaling=8;
    positive.aeg_rate_scaling_center=60U;
    positive.aeg_release_rate=60U;
    qs300::Swp00H8AegReleaseContext context{};
    context.available=true;
    context.selector_guard=0x20U;
    context.selector_table_index=7U;
    context.rate_context=0x45U;
    context.global_selector_enable=1U;
    qs300::Swp00H8AegReleaseResult result{};
    if (!require(resolver.resolve(positive,64U,context,result,error),
                 "resolve positive context branch"))
        return 1;
    if (!require(result.runtime_release_index==3U,
                 "selector index table entry must select runtime +0x3F"))
        return 1;
    if (!require(result.key_scaling_adjustment==2,
                 "AEG key-scaling byte must be sign-extended as +2"))
        return 1;
    if (!require(result.rate_before_key_scaling==55U &&
                 result.swp00_release_speed==114U,
                 "positive rate lookup must use min(Element release, ROM table)"))
        return 1;

    // Negative context branch: floor(-2/2)=-1; the direct rate rises by one.
    // Key scaling is -2 (Element rate 0x38, center 60, key 64).
    qs300::FactoryVoiceElement negative{};
    negative.aeg_rate_scaling=-8;
    negative.aeg_rate_scaling_center=60U;
    negative.aeg_release_rate=20U;
    context={};
    context.available=true;
    context.selector_guard=0x40U; // selector guard fails, so runtime index falls back to 1
    context.rate_context=0x3EU;
    if (!require(resolver.resolve(negative,64U,context,result,error),
                 "resolve negative context branch"))
        return 1;
    if (!require(result.runtime_release_index==1U,
                 "selector guard failure must select fallback index 1"))
        return 1;
    if (!require(result.key_scaling_adjustment==-2,
                 "negative AEG key-scaling byte must be sign-extended"))
        return 1;
    if (!require(result.rate_before_key_scaling==21U &&
                 result.swp00_release_speed==38U,
                 "negative context branch must preserve arithmetic right shift"))
        return 1;

    // A base Element Release rate above 0x37 bypasses the non-positive
    // context adjustment unchanged; only the final +key-scale clamp applies.
    auto highRelease=negative;
    highRelease.aeg_rate_scaling=0;
    highRelease.aeg_release_rate=0x40U;
    context={};
    context.available=true;
    context.rate_context=0x3EU;
    if (!require(resolver.resolve(highRelease,60U,context,result,error),
                 "resolve high incoming Release rate"))
        return 1;
    if (!require(result.rate_before_key_scaling==0x40U &&
                 result.swp00_release_speed==0x7EU,
                 "incoming rate above 0x37 must bypass direct-branch rate adjustment"))
        return 1;

    // Global selector disabled: fallback index 1, not the populated context index 4.
    auto fallback=positive;
    fallback.aeg_rate_scaling=0;
    fallback.aeg_release_rate=50U;
    context={};
    context.available=true;
    context.selector_guard=0x10U;
    context.selector_table_index=5U;
    context.rate_context=0x45U;
    context.global_selector_enable=0U;
    if (!require(resolver.resolve(fallback,64U,context,result,error),
                 "resolve global-selector fallback"))
        return 1;
    if (!require(result.runtime_release_index==1U,
                 "disabled global selector must use fallback index 1"))
        return 1;
    if (!require(result.swp00_release_speed==100U,
                 "fallback rate conversion must use fallback index 1 table offset"))
        return 1;

    // A table address outside the audited 64-byte table is rejected safely.
    context.global_selector_enable=1U;
    context.selector_table_index=0x7FU;
    context.rate_context=0xFFU;
    if (!require(!resolver.resolve(fallback,64U,context,result,error),
                 "out-of-range ROM table access must be rejected"))
        return 1;

    context.available=false;
    if (!require(!resolver.resolve(fallback,64U,context,result,error),
                 "missing H8 Element context must not fabricate a Release value"))
        return 1;

    std::cout << "QS300 H8 AEG Release resolver tests passed\n";
    return 0;
}
