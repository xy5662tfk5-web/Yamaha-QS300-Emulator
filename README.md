# Yamaha QS300 Emulator

Independent C++17 research project for emulating the Yamaha QS300, kept separate from the CS1x project.

## Current implementation

- CMake/C++17 core, firmware ROM audit and private RuntimeBundle validation.
- C++ `FactoryVoiceBank` parser for the 128 compact factory Normal Voice records from the verified Main/SubCPU ROM regions; preserves all raw Common/Element bytes and exposes decoded Wave Number, key/velocity limits, pitch shift/detune, filter, level, pan and AEG fields.
- C++ `Swp00WaveDirectory` resolves Wave Number + MIDI note to the exact 16-byte AWM2 descriptor from the SubCPU ROM, validating all 246 Wave Number groups, 1,141 descriptors and contiguous MIDI 0–127 key maps.
- C++ `FactoryVoicePlaybackResolver` connects each factory Voice Element to its exact AWM2 descriptor for a MIDI note/velocity and builds the descriptor-backed SWP00 stream address/loop/format config. It deliberately leaves pitch and AWM2 register conversion to the still-incomplete H8 stage.
- H8-derived MIDI pitch bend is now implemented in the reference renderer: 14-bit wheel input, RPN 0/0 sensitivity (0–24 semitones), firmware-compatible 16-bit cent arithmetic, and live updates to already-playing SWP00 streams.
- C++ `Swp00NoteRecordMap` resolves the H8 note-index + map-page lookup into the 353-entry, 30-byte sample-record pool; it validates all 23 pages, 1,359 active entries and complete record-pool use, while preserving record bytes raw.
- C++ `Swp00MapPageSelectorTables` reads the H8's three 128-byte selector/class tables and verifies the page-base formula `0x3E048 + selector × 0x100`; upstream Program/Voice/Element semantics remain unresolved.
- C++ `Q3VBankImage` structural reader for the 32-KiB `YQ3VIC V1.00` full User Voice bank: extracts 128 Common records, 280 raw 80-byte Element-pool records, and preserves the 16-byte per-slot extension and 3-byte trailer without guessing their meaning. The `qs300_q3v_inspect` tool inspects full Q3V banks; the archive CI runs it against extracted 32-KiB Q3V files.
- SWP00 streaming block for PCM16, packed PCM12, PCM8 and compressed8 DPCM.
- Sample and community/reference voice-zone parser for the private QS300 Wave ROM catalog.
- Per-channel AWM2 blocks: envelope, low-pass filter, LFO, gain/pan and dry/effect sends (registers 0x20–0x2f).
- One-channel stream/voice runtime and a 32-slot dry AWM2 MIDI renderer.
- Offline qs300_render_probe utility that writes a deterministic 44.1 kHz stereo WAV for one bank/program/key/velocity selection.
- A shared SWP00 output-scale helper maps the pre-MEG AWM2 dry accumulator through MAME's `>> 6` and 18-bit DAC scale consistently in both JUCE and the offline WAV probe.
- JUCE editor embeds the 3D SVG front panel as a vector resource from the canonical `assets/qs300_panel_svg/qs300_front_panel_3d.svg` source; the build no longer depends on reconstructing the old split gzip/Base64 segments. The panel exposes MIDI Bank Select, Program Change, Cutoff, Resonance, Attack, Release and two assignable host parameters.
- The plug-in can load the private RuntimeBundle from its editor context menu and route sample-accurate MIDI events through the 32-slot dry renderer. Sustain CC64 is tracked per MIDI channel; CC123 releases notes respecting the pedal, while CC120 immediately clears that channel's voices.
- A separate local ROM loader verifies each original QS300 Main CPU, SubCPU, Wave and optional LCD chip by CRC32 and verifies the assembled H8/Wave region fingerprints.
- The verified SubCPU 1,201-entry pitch mantissa curve at 0x2D99A can be loaded into the renderer from the checked firmware ROM set. When both firmware and RuntimeBundle are loaded, note-on pitch words use the firmware curve instead of the fallback floating-point approximation.
- MAME-derived SWP00 MEG post-AWM2 processor: all four Variation modes, Chorus, Reverb, delay memories, fixed-point LFO/interpolation and a loader for 64 offset words, 192 constant words and the control byte. It is wired into the renderer and intentionally stays in dry-bypass until a complete firmware-derived MEG register image is loaded.

## Important fidelity boundary

The 128 factory Normal Voice parameter records have now been recovered from the supplied QS300 SubCPU ROM and structurally decoded. The C++ `FactoryVoiceBank` reads these records from the normalized regions held by the verified `FirmwareRomSet`, checks the 128-record table boundary and zero terminators, and retains raw parameter bytes for later conversion. CrystaLake (preset 1) is confirmed at ROM offset 0x64094 with three enabled Elements and Yamaha Wave Numbers 215/227/227. However, the current audible renderer still selects the separate community/reference voice-zone catalog and provisional 16-byte AWM2 control profiles. Factory Wave Number-to-descriptor/key-zone selection is now connected through the C++ FactoryVoicePlaybackResolver, which produces a complete per-note factory Element/sample-selection plan. That plan is not yet connected to the audible renderer because Address Offset, root pitch, firmware-derived pitch/envelope/filter register conversion and the normal-playback caller remain open. The MAME-derived MEG DSP is implemented and connected after AWM2, but it stays in dry-bypass until the complete runtime coefficient/offset image is recovered. Do not describe this build as a complete or hardware-identical QS300.

The separate raw-ROM loader verifies and retains the chip images; it does not yet execute the H8 firmware or generate factory voice descriptors.

## Build core and run tests

Requires CMake 3.20+ and a C++17 compiler.

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
~~~

## Build AU, VST3 and Standalone

JUCE is fetched by CMake when the plugin option is enabled.

~~~sh
cmake -S . -B build-plugin -DCMAKE_BUILD_TYPE=Release \
  -DQS300_BUILD_JUCE_PLUGIN=ON \
  -DCMAKE_OSX_ARCHITECTURES=x86_64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build build-plugin --parallel 2
~~~

The macOS GitHub Actions workflow builds Intel x86_64 targets for macOS 12.0 or later.

## Load the experimental voice RuntimeBundle

Extract the private RuntimeBundle directory so it contains runtime.ini, wave1.bin, samples.psv and voices.psv. In the plug-in, right-click the panel and select “Load experimental QS300 RuntimeBundle...”. Then play MIDI notes or choose Bank MSB 127, Bank LSB 0–8 and Program 1–128. This path renders dry AWM2 only.

For an offline WAV audition:

~~~sh
./build/qs300_render_probe "/path/to/RuntimeBundle" 127 0 1 60 100 /tmp/qs300-program-001-c4.wav
~~~

The command prints the matched element count, peak/RMS and any SWP00 stream faults. A non-zero WAV verifies that the sample/voice route is audible; it does not verify that the provisional register profile matches Yamaha factory firmware.

To enable the firmware-derived pitch curve in the plug-in, also extract the supplied QS300 ROM archive and use the panel context menu item “Load QS300 firmware ROM folder...”. Load the RuntimeBundle and ROM folder in either order. The ROM loader verifies the original chip fingerprints; once both are active, the renderer uses the 1,201-entry SubCPU pitch curve for note-on pitch words. The audible voice zones and AWM2 control profiles remain experimental/reference data.

## Audit the supplied original firmware ROM set

~~~sh
python3 tools/qs300_firmware_audit.py "/path/to/qs300.zip"
python3 tools/qs300_meg_profile_audit.py "/path/to/qs300.zip"
python3 tools/qs300_meg_record_extract.py "/path/to/qs300.zip"
python3 tools/qs300_h8_dispatch_table_audit.py "/path/to/qs300.zip"
python3 tools/qs300_h8_sample_test_audit.py "/path/to/qs300.zip"
python3 tools/qs300_h8_mailbox_audit.py "/path/to/qs300.zip"
python3 tools/qs300_h8_pitch_audit.py "/path/to/qs300.zip"
python3 tools/qs300_h8_awm2_parameter_writer_audit.py "/path/to/qs300.zip"
python3 tools/qs300_h8_parameter_shadow_audit.py "/path/to/qs300.zip"
python3 tools/qs300_factory_voice_rom_audit.py "/path/to/qs300.zip"
python3 tools/qs300_factory_voice_awm2_crosswalk.py "/path/to/qs300.zip" "/path/to/QS300-AWM2-SWP00-Reference-Data.zip" "/path/to/qs300_factory_voice_audit.json" --output reports/qs300_factory_voice_awm2_crosswalk.json
python3 tools/qs300_factory_voice_awm2_crosswalk.py "/path/to/qs300.zip" "/path/to/QS300-AWM2-SWP00-Reference-Data.zip" "/path/to/qs300_factory_voice_audit.json" --output reports/qs300_factory_voice_awm2_crosswalk.json
python3 tools/qs300_sysex_bank_audit.py --root . --output reports/qs300_sysex_bank_inventory.json
python3 tools/qs300_native_disk_file_audit.py --root . --output reports/qs300_native_disk_file_inventory.json
~~~

The first tool verifies the five Main CPU/SubCPU/SWP00 ROM chips against MAME CRC32 and SHA-1 fingerprints, optionally checks the LCD CGROM, assembles H8 regions with the correct per-chip word swap, and reports the reset vectors. The second verifies the SubCPU MEG profile/index tables and exact SHA-1 values of three static 16-bit lookup tables. The third verifies the two MEG ROM selector maps and 22 coefficient/offset records. The fourth verifies the SubCPU indirect-dispatch banks and byte-queue path. The fifth verifies the channel-0 diagnostic sample's firmware register writes, then decodes the 1-kHz packed-PCM12 tone from the original Wave ROM. The sixth verifies the MainCPU-to-SubCPU mailbox handshake, both buffered sender loops, three four-byte packet-buffer call candidates (reachability not proven), the SubCPU input queue path and direct bank-flag writes. The seventh verifies the 1,201-entry SubCPU pitch mantissa curve, its ROM hash, two callers of routine 0x09B14, the indexed firmware table read and the 16-bit pitch-result stores into RAM shadow 0x611FC0. The eighth verifies the RAM-shadow-to-SWP00 parameter writer's direct register copies. The ninth inventories direct SubCPU reads/writes to the RAM shadow and fingerprints two candidate upstream population blocks; their normal-playback reachability is not established. The factory Voice audit applies MAME's word-swap normalization, parses the 128 compact SubCPU records from 0x64094, validates zero terminators, and compares the Main CPU name/category table at 0x2CF82. All tools are read-only; they do not save or include ROM bytes in the repository. The bank audit scans MIDI SysEx dumps and bulk-dump requests; the native disk audit fingerprints Q3V/Q3A/Q3S/QVB files without guessing their undocumented internal record structures.

To inspect the H8 note-index sample-record lookup (the map page selector is still opaque):

~~~sh
./build/qs300_note_record_probe "/path/to/qs300-roms" 0 60
~~~

To inspect a factory voice at a specific note and velocity using the original SubCPU ROM, Wave Number directory and factory Normal Voice table:

~~~sh
./build/qs300_factory_voice_probe "/path/to/qs300-roms" 1 60 100
~~~

The probe prints the descriptors selected for each enabled Element and the resolver-produced SWP00 stream fields. It does not apply non-zero Element Address Offset or fabricate unresolved pitch/envelope/filter register conversion.

## Reference data

The private reference bundle contains a 4 MiB QS300 SWP00 Wave ROM with CRC32 4261C0BC, 1,481 sample records, 12,167 key/velocity zones, 2,213 active elements and 1,088 community/reference voice selectors. Separately, the factory ROM audit recovers 128 factory Normal Voice records; this data is parsed from the original CPU ROM at build/research time and is not replaced by the 1,088-entry community catalog. The repository now also contains 19 native disk-data files (11 Q3A, 4 Q3V, 1 Q3S and 3 QVB) and a SysEx corpus with 1,472 Voice dumps plus 128 requests covering all 128 User Voice addresses. These are independent user-bank/song fixtures for decoder validation, not authenticated copies of the factory Preset ROM. See docs/qs300-native-disk-file-findings.md. ROM binaries and private RuntimeBundle files are intentionally excluded from this public repository.

## Next milestones

1. Reverse-engineer the non-zero factory Element Address Offset conversion for the 52 affected Elements; the raw values are retained but not applied yet.
2. Recover factory root pitch, note scaling, part tuning and the H8 pitch-word conversion/caller path into RAM shadow 0x611FC0.
3. Connect the resolved factory descriptors to the 32-slot AWM2 renderer and replace provisional per-zone control profiles with firmware-derived pitch, AEG/FEG, LFO, level/pan and effect-send register writes.
4. Trace normal Note On/Program Change reachability and exact channel allocation/voice stealing.
5. Render CrystaLake dry at multiple notes and compare against a physical QS300 or trusted hardware recording; expand to all 128 presets after the first match.
6. Recover the complete runtime MEG coefficient/offset image and validate Reverb, Chorus and Variation against MAME/hardware.
7. Reconstruct the 24-part sequencer/pattern behavior, controller map and SysEx.

Inspect a full User Voice bank with `build/qs300_q3v_inspect path/to/bank.q3v`. See docs/qs300-sound-engine-gap-analysis.md, docs/qs300-firmware-analysis.md, docs/qs300-factory-voice-playback-plan.md, docs/qs300-factory-voice-rom-layout.md, docs/qs300-crystalake-awm2-descriptor-inventory.md, docs/qs300-factory-voice-awm2-crosswalk.md, docs/qs300-h8-note-record-lookup.md, docs/qs300-native-disk-file-findings.md, docs/qs300-q3v-bank-layout.md, docs/swp00-sample-stream.md, docs/swp00-voice-blocks.md and docs/swp00-device-core.md.
