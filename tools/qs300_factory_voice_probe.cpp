#include "qs300/factory_voice_bank.hpp"
#include "qs300/factory_voice_playback_resolver.hpp"
#include "qs300/firmware_rom_set.hpp"
#include "qs300/swp00_wave_directory.hpp"
#include "qs300/reference_voice_bank.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <set>
#include <string>

namespace {
void print_hex_byte(std::uint8_t value) {
    std::cout << std::hex << std::uppercase << std::setw(2)
              << std::setfill('0') << static_cast<unsigned>(value)
              << std::dec;
}

void print_hex_word(std::uint32_t value, unsigned width) {
    std::cout << "0x" << std::hex << std::uppercase << std::setw(static_cast<int>(width))
              << std::setfill('0') << value << std::dec;
}

void usage() {
    std::cerr << "Usage: qs300_factory_voice_probe <rom-directory> [voice-slot=1] [midi-note=60] [velocity=100] [render-frames=8192] [allow-unapplied-address-offset] [scan-all-keys]\n";
}
}

int main(int argc, char** argv) {
    if (argc < 2 || argc > 8) {
        usage();
        return 2;
    }

    const std::filesystem::path rom_directory(argv[1]);
    unsigned slot = 1U;
    unsigned note = 60U;
    unsigned velocity = 100U;
    unsigned render_frames = 8192U;
    bool allow_unapplied_address_offset = false;
    bool scan_all_keys = false;
    try {
        if (argc >= 3) slot = static_cast<unsigned>(std::stoul(argv[2]));
        if (argc >= 4) note = static_cast<unsigned>(std::stoul(argv[3]));
        if (argc >= 5) velocity = static_cast<unsigned>(std::stoul(argv[4]));
        if (argc >= 6) render_frames = static_cast<unsigned>(std::stoul(argv[5]));
        for (int argument = 6; argument < argc; ++argument) {
            const std::string option(argv[argument]);
            if (option == "allow-unapplied-address-offset") {
                allow_unapplied_address_offset = true;
            } else if (option == "scan-all-keys") {
                scan_all_keys = true;
            } else {
                usage();
                return 2;
            }
        }
    } catch (...) {
        usage();
        return 2;
    }
    if (slot < 1U || slot > 128U || note > 127U || velocity < 1U ||
        velocity > 127U || render_frames < 1U || render_frames > 441000U ||
        (scan_all_keys && slot != 1U)) {
        usage();
        if (scan_all_keys && slot != 1U)
            std::cerr << "scan-all-keys is reserved for factory Voice 001 (CrystaLake).\n";
        return 2;
    }

    qs300::FirmwareRomSet firmware;
    std::string error;
    if (!firmware.load_directory(rom_directory, error)) {
        std::cerr << "ROM load failed: " << error << "\n";
        return 1;
    }

    qs300::FactoryVoiceBank factory;
    if (!factory.load(firmware, error)) {
        std::cerr << "Factory Voice ROM parse failed: " << error << "\n";
        return 1;
    }

    qs300::Swp00WaveDirectory waves;
    if (!waves.load(firmware, error)) {
        std::cerr << "AWM2 Wave Number directory parse failed: " << error << "\n";
        return 1;
    }

    qs300::FactoryVoicePlaybackResolver playback;
    if (!playback.load(firmware, error)) {
        std::cerr << "Factory playback resolver failed: " << error << "\n";
        return 1;
    }
    qs300::FactoryVoiceNotePlan note_plan;
    if (!playback.resolve(static_cast<std::uint8_t>(slot),
                          static_cast<std::uint8_t>(note),
                          static_cast<std::uint8_t>(velocity),
                          note_plan, error)) {
        std::cerr << "Factory note resolution failed: " << error << "\n";
        return 1;
    }

    const auto* voice = factory.voice(static_cast<std::uint8_t>(slot));
    if (voice == nullptr) {
        std::cerr << "Factory Voice slot not found\n";
        return 1;
    }

    std::cout << "QS300 factory Voice " << static_cast<unsigned>(voice->slot)
              << ": " << voice->name << "\n";
    std::cout << "  Note / velocity probe: " << note << " / " << velocity << "\n";
    std::cout << "  Active Elements: " << voice->elements.size() << "\n";
    std::cout << "  Wave directory: " << waves.summary().wave_group_count
              << " Wave Numbers, " << waves.summary().descriptor_count
              << " descriptors; all groups cover MIDI 0..127\n";
    std::cout << "  Factory resolver active Elements: "
              << note_plan.element_count << "\n";

    for (const auto& element : voice->elements) {
        std::cout << "\n  Element " << static_cast<unsigned>(element.number)
                  << " | WN " << element.wave_number
                  << " | element keys " << static_cast<unsigned>(element.note_low)
                  << "-" << static_cast<unsigned>(element.note_high)
                  << " | velocity " << static_cast<unsigned>(element.velocity_low)
                  << "-" << static_cast<unsigned>(element.velocity_high) << "\n";
        std::cout << "    note shift: " << element.note_shift
                  << " | detune: " << element.detune_cents << " cents\n";
        std::cout << "    Address Offset (raw): ";
        print_hex_word(element.address_offset, 4U);
        if (element.address_offset != 0U)
            std::cout << " (not applied: firmware address-offset conversion remains unresolved)";
        std::cout << "\n";

        if (note < element.note_low || note > element.note_high ||
            velocity < element.velocity_low || velocity > element.velocity_high) {
            std::cout << "    not active at this note/velocity\n";
            continue;
        }

        const auto* descriptor = waves.select(element.wave_number,
                                               static_cast<std::uint8_t>(note));
        if (descriptor == nullptr) {
            std::cout << "    ERROR: Wave Number / note did not resolve\n";
            return 1;
        }

        std::cout << "    selected descriptor: " << descriptor->descriptor_index
                  << " | descriptor keys " << static_cast<unsigned>(descriptor->key_low)
                  << "-" << static_cast<unsigned>(descriptor->key_high) << "\n";
        std::cout << "    sample address anchor: ";
        print_hex_word(descriptor->loop_anchor_address, 6U);
        std::cout << " | pre-loop samples: " << descriptor->samples_before_loop
                  << " | loop samples: " << descriptor->loop_samples << "\n";
        std::cout << "    format/control: ";
        print_hex_byte(descriptor->format_control);
        std::cout << " | descriptor byte 13: ";
        print_hex_byte(descriptor->raw[13U]);
        std::cout << " | terminal-key marker: "
                  << (descriptor->terminal_key_marker ? "yes" : "no") << "\n";
        std::cout << "    descriptor bytes: ";
        for (std::size_t i = 0; i < descriptor->raw.size(); ++i) {
            if (i) std::cout << ' ';
            print_hex_byte(descriptor->raw[i]);
        }
        std::cout << "\n";
    }

    std::size_t unapplied_address_offset_count = 0U;
    for (std::size_t i = 0U; i < note_plan.element_count; ++i) {
        if (note_plan.elements[i].element.address_offset != 0U)
            ++unapplied_address_offset_count;
    }
    std::cout << "\nUnapplied Address Offset Elements in this note: "
              << unapplied_address_offset_count << "\n";
    if (unapplied_address_offset_count != 0U && !allow_unapplied_address_offset) {
        std::cerr << "Refusing an exact-render smoke-test claim: this note has "
                  << unapplied_address_offset_count
                  << " active Element(s) with non-zero Address Offset, and the "
                     "QS300 H8 address-offset conversion is not implemented.\n"
                  << "Use the final allow-unapplied-address-offset argument only "
                     "for exploratory playback; the resulting sound is not an "
                     "Address Offset validation.\n";
        return 3;
    }
    if (unapplied_address_offset_count != 0U)
        std::cout << "WARNING: exploratory render only; Address Offset is ignored.\n";

    std::cout << "\nResolver-produced SWP00 stream fields (pitch is supplied by the H8 stage):\n";
    for (std::size_t i = 0; i < note_plan.element_count; ++i) {
        const auto& item = note_plan.elements[i];
        const auto stream = item.make_stream_config(0U);
        std::cout << "  E" << static_cast<unsigned>(item.element.number)
                  << " -> descriptor " << item.descriptor.descriptor_index
                  << " | anchor ";
        print_hex_word(stream.loop_anchor_address, 6U);
        std::cout << " | pre-loop " << stream.samples_before_loop
                  << " | loop " << stream.loop_samples
                  << " | format ";
        print_hex_byte(stream.format);
        std::cout << " | raw Address Offset ";
        print_hex_word(item.element.address_offset, 4U);
        std::cout << " (not applied)\n";
    }

    // Run the same complete factory-firmware activation used by the plug-in.
    // This exercises all 128 per-program MEG profile loads before rendering the
    // selected Voice through the actual Wave ROM and SWP00 channel mixer.
    qs300::ReferenceVoiceRenderer renderer;
    if (!renderer.load_factory_firmware(firmware, error)) {
        std::cerr << "Factory renderer / MEG activation failed: " << error << "\n";
        return 1;
    }
    if (!renderer.load_firmware_pitch_curve(firmware.sub_cpu_rom(), error)) {
        std::cerr << "Factory pitch-curve load failed: " << error << "\n";
        return 1;
    }
    if (!renderer.factory_voice_mode() || !renderer.meg_configured() ||
        !renderer.firmware_pitch_curve_ready()) {
        std::cerr << "Factory renderer did not reach its fully configured state\n";
        return 1;
    }

    renderer.set_program(0U, 0U, static_cast<std::uint8_t>(slot));
    const auto started = renderer.note_on(
        0U, static_cast<std::uint8_t>(note),
        static_cast<std::uint8_t>(velocity), 44100.0);
    if (started != note_plan.element_count) {
        std::cerr << "Factory Note On started " << started
                  << " Elements; resolver selected " << note_plan.element_count
                  << "\n";
        return 1;
    }

    const auto magnitude = [](std::int32_t value) noexcept -> std::uint64_t {
        const auto wide = static_cast<std::int64_t>(value);
        return static_cast<std::uint64_t>(wide < 0 ? -wide : wide);
    };
    std::uint64_t peak = 0U;
    unsigned active_frames = 0U;
    unsigned nonzero_frames = 0U;
    std::uint32_t fault_channels = 0U;
    std::uint32_t last_active_channels = 0U;
    for (unsigned frame_index = 0U; frame_index < render_frames; ++frame_index) {
        const auto frame = renderer.render_sample();
        last_active_channels = frame.active_channels;
        fault_channels |= frame.fault_channels;
        if (frame.active_channels != 0U)
            ++active_frames;
        if (frame.dry_left != 0 || frame.dry_right != 0)
            ++nonzero_frames;
        peak = std::max(peak, magnitude(frame.dry_left));
        peak = std::max(peak, magnitude(frame.dry_right));
    }

    std::cout << "\nFactory renderer smoke test:\n";
    std::cout << "  Factory mode: " << (renderer.factory_voice_mode() ? "active" : "inactive") << "\n";
    std::cout << "  MEG profile processor: " << (renderer.meg_configured() ? "configured" : "bypassed") << "\n";
    std::cout << "  Firmware pitch curve: " << (renderer.firmware_pitch_curve_ready() ? "loaded" : "missing") << "\n";
    std::cout << "  Note On Elements started: " << started << "\n";
    std::cout << "  Rendered frames: " << render_frames << "\n";
    std::cout << "  Frames with active SWP00 channels: " << active_frames << "\n";
    std::cout << "  Frames with non-zero output: " << nonzero_frames << "\n";
    std::cout << "  Output peak (pre-DAC accumulator): " << peak << "\n";
    std::cout << "  Last active-channel mask: 0x" << std::hex << last_active_channels << std::dec << "\n";
    std::cout << "  Fault-channel mask: 0x" << std::hex << fault_channels << std::dec << "\n";
    std::cout << "  Unapplied Address Offset Elements: "
              << unapplied_address_offset_count << "\n";
    if (unapplied_address_offset_count != 0U)
        std::cout << "  Result classification: exploratory only (not offset-faithful).\n";
    else
        std::cout << "  Result classification: address-offset-safe for this selected note.\n";

    if (active_frames == 0U || nonzero_frames == 0U || peak == 0U ||
        fault_channels != 0U) {
        std::cerr << "Factory note did not produce a clean non-zero SWP00 render\n";
        return 1;
    }
    if (scan_all_keys) {
        // CrystaLake is the first factory Voice whose three active Elements
        // all have Address Offset == 0. Sweep every key so each ROM key-split
        // descriptor is exercised through the same SWP00 renderer.
        const std::set<std::uint32_t> expected_descriptors{
            1002U, 1003U, 1004U, 1005U, 1006U, 1007U,
            1065U, 1066U, 1067U, 1068U
        };
        std::set<std::uint32_t> selected_descriptors;
        const auto sweep_frames = std::min(render_frames, 2048U);
        std::size_t scanned_notes = 0U;
        std::size_t started_elements = 0U;
        std::size_t keys_with_nonzero_output = 0U;
        std::uint64_t sweep_nonzero_frames = 0U;
        std::uint64_t sweep_output_peak = 0U;
        std::uint32_t sweep_fault_channels = 0U;

        for (unsigned sweep_note = 0U; sweep_note <= 127U; ++sweep_note) {
            qs300::FactoryVoiceNotePlan sweep_plan;
            if (!playback.resolve(1U, static_cast<std::uint8_t>(sweep_note),
                                  static_cast<std::uint8_t>(velocity),
                                  sweep_plan, error)) {
                std::cerr << "CrystaLake key sweep resolution failed at MIDI "
                          << sweep_note << ": " << error << "\n";
                return 1;
            }
            if (sweep_plan.element_count != 3U) {
                std::cerr << "CrystaLake MIDI " << sweep_note
                          << " resolved " << sweep_plan.element_count
                          << " Elements; expected all three factory Elements.\n";
                return 1;
            }
            for (std::size_t element_index = 0U;
                 element_index < sweep_plan.element_count; ++element_index) {
                const auto& item = sweep_plan.elements[element_index];
                if (item.element.address_offset != 0U) {
                    std::cerr << "CrystaLake MIDI " << sweep_note
                              << " contains a non-zero Element Address Offset; "
                                 "the exact sweep is not valid.\n";
                    return 1;
                }
                selected_descriptors.insert(item.descriptor.descriptor_index);
            }

            renderer.all_sound_off();
            renderer.set_program(0U, 0U, 1U);
            const auto sweep_started = renderer.note_on(
                0U, static_cast<std::uint8_t>(sweep_note),
                static_cast<std::uint8_t>(velocity), 44100.0);
            if (sweep_started != sweep_plan.element_count) {
                std::cerr << "CrystaLake MIDI " << sweep_note
                          << " started " << sweep_started << " SWP00 channels; expected "
                          << sweep_plan.element_count << ".\n";
                return 1;
            }

            std::size_t note_nonzero_frames = 0U;
            std::uint64_t note_output_peak = 0U;
            for (unsigned frame_index = 0U; frame_index < sweep_frames; ++frame_index) {
                const auto frame = renderer.render_sample();
                sweep_fault_channels |= frame.fault_channels;
                if (frame.dry_left != 0 || frame.dry_right != 0) {
                    ++note_nonzero_frames;
                    ++sweep_nonzero_frames;
                }
                note_output_peak = std::max(note_output_peak, magnitude(frame.dry_left));
                note_output_peak = std::max(note_output_peak, magnitude(frame.dry_right));
                if (frame.fault_channels != 0U) {
                    std::cerr << "SWP00 stream fault at CrystaLake MIDI "
                              << sweep_note << ", frame " << frame_index
                              << ": channel mask 0x" << std::hex
                              << frame.fault_channels << std::dec << "\n";
                    return 1;
                }
                if (frame_index == 0U) {
                    const auto expected_mask = (std::uint32_t{1} << sweep_started) - 1U;
                    if ((frame.active_channels & expected_mask) != expected_mask) {
                        std::cerr << "CrystaLake MIDI " << sweep_note
                                  << " did not activate all expected SWP00 channels.\n";
                        return 1;
                    }
                }
            }
            if (note_nonzero_frames == 0U || note_output_peak == 0U) {
                std::cerr << "CrystaLake MIDI " << sweep_note
                          << " reached SWP00 but produced no non-zero audio output.\n";
                return 1;
            }
            ++keys_with_nonzero_output;
            sweep_output_peak = std::max(sweep_output_peak, note_output_peak);
            renderer.all_sound_off();
            ++scanned_notes;
            started_elements += sweep_started;
        }

        if (selected_descriptors != expected_descriptors) {
            std::cerr << "CrystaLake key sweep selected " << selected_descriptors.size()
                      << " unique descriptors; expected the ten audited key-split "
                         "descriptors. Actual:";
            for (const auto descriptor : selected_descriptors)
                std::cerr << " " << descriptor;
            std::cerr << "\n";
            return 1;
        }
        if (sweep_fault_channels != 0U) {
            std::cerr << "CrystaLake key sweep reported SWP00 faults: 0x"
                      << std::hex << sweep_fault_channels << std::dec << "\n";
            return 1;
        }

        if (keys_with_nonzero_output != 128U) {
            std::cerr << "CrystaLake produced non-zero audio for "
                      << keys_with_nonzero_output << " of 128 MIDI keys.\n";
            return 1;
        }

        std::cout << "\nCrystaLake full-key SWP00 sweep:\n";
        std::cout << "  MIDI keys checked: " << scanned_notes << " / 128\n";
        std::cout << "  Factory Elements started: " << started_elements
                  << " / 384\n";
        std::cout << "  Keys with non-zero output: " << keys_with_nonzero_output
                  << " / 128\n";
        std::cout << "  Non-zero output frames: " << sweep_nonzero_frames << "\n";
        std::cout << "  Maximum output peak: " << sweep_output_peak << "\n";
        std::cout << "  Frames rendered per key: " << sweep_frames << "\n";
        std::cout << "  Unique Wave descriptors selected: "
                  << selected_descriptors.size() << " / 10\n";
        std::cout << "  Address Offset on all active Elements: zero\n";
        std::cout << "  SWP00 stream faults: none\n";
        std::cout << "  Result classification: full-key address-safe Wave-to-SWP00 "
                     "path verified for CrystaLake.\n";
    }

    return 0;
}
