# Project status

Date: 2026-12-22

## Repository and latest verified build

- Public repository: https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator
- Default branch: `main`.
- Current verified HEAD: `6e98f06613188d2382f88f5f95762454d67c1f87`.
- Core CI run [51045522933](https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator/actions/runs/51045522933): Ubuntu and Intel macOS 15 jobs both passed after the documentation refresh.
- JUCE build run [51040829413](https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator/actions/runs/51040829413): Intel x86_64 AU, VST3 and Standalone builds passed; core tests and artifact checks also passed.
- Build artifact: `QS300-Intel-macOS-AU-VST3-Standalone`, 15,271,758 bytes, SHA-256 `c9c68b7a10c4b45ed0e72a6580bfc571f275bbd3fa93ee328d602a7b2ee49544`. It contains the AU component, VST3 bundle, Standalone app and `qs300_render_probe`.
- ROM dumps and private RuntimeBundle files remain outside Git.

## Implemented in the current tree

- C++17/CMake host-independent audio core and CI on Ubuntu plus Intel macOS.
- RuntimeBundle structure, Wave ROM CRC, sample records and voice-zone parser.
- SWP00 sample streaming/decoding for PCM16, packed PCM12, PCM8 and compressed8 DPCM, with phase accumulation, pitch step, interpolation, looping and bounds checks.
- Per-channel AWM2 envelope, low-pass filter, LFO, mixer and dry/reverb/chorus/variation send routing.
- 32-slot dry AWM2 MIDI renderer, including up to four matching element zones per note, note-on/off, sustain, all-notes-off, all-sound-off and provisional voice stealing.
- MAME-derived SWP00 MEG processor with four Variation branches, Chorus, Reverb, fixed-point LFO/interpolation and the reference delay-buffer layout. It is connected after the AWM2 mix.
- MEG register-file mirror: 64 offset words, 192 constant words and the control byte.
- JUCE editor with the embedded 3D SVG panel, MIDI input, bank/program selection, six front-panel controls, and separate RuntimeBundle/ROM-folder loaders.
- Intel macOS AU, VST3 and Standalone targets; the latest CI verifies that all three output bundles exist and are valid x86_64 builds for macOS 12+.
- ROM audit, voice/sample probes, offline WAV render probe, MEG profile/record extractors and core regression tests.

## Verified ROM and RuntimeBundle inputs

The supplied `qs300.zip` was re-audited directly. All five sound/control ROM chips and the optional LCD CGROM match the expected MAME file sizes, CRC32 and SHA-1 fingerprints. After the per-chip H8 word swap, the assembled Main CPU region is 2 MiB, CRC32 `938E8F14`, SHA-1 `094f1a606ac2394a81e07b6cbbc187a997ee1081`; the SubCPU is 512 KiB, CRC32 `9E719C4F`; and the 4-MiB Wave ROM is CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.

The supplied private RuntimeBundle has:
- `wave1.bin`: 4 MiB, CRC32 `4261C0BC`, matching the audited QS300 Wave ROM.
- `samples.psv`: 1,481 records — 619 PCM12, 571 compressed8 and 291 PCM8.
- `voices.psv`: 12,167 key/velocity zones, 2,213 active elements and 1,088 selectors.
- `runtime.ini` declares `CS1X_RUNTIME_BUNDLE_V3`; selector MSB 127 and zero-based LSB values are a private experimental namespace, not Yamaha factory MIDI bank numbers.

A direct local data audit found no invalid sample spans/format labels, no unknown voice-to-sample references and no out-of-range voice-zone/register values. All 1,481 sample records are referenced. The maximum number of simultaneously matching zones for an exact selector/key/velocity is four, within the current renderer's element limit.

This validates ROM identity and the supplied bundle's internal catalog consistency. The private voice catalog is community/reference-derived, not an authenticated factory QS300 preset dump.

## Firmware and MEG evidence

- The normalized H8 reset vectors resolve to Main CPU `0x001876` and SubCPU `0x000116`.
- The SubCPU reset path reaches a 32-slot SWP00 channel initialization routine.
- A separate channel-0 sample/pan test path was traced at `0x015556`. It is not a verified factory musical voice; its PCM16 address at `0x0A4000` overlaps a catalog descriptor labeled compressed8, so that conflict remains open.
- Static MEG profile/index tables, parameter lookup paths, two bounded ROM selector maps and 22 coefficient/offset record fingerprints are documented. Direct checks against the supplied SubCPU ROM confirm all three lookup-table hashes, both selector-map hashes and all 22 record hashes.
- The firmware audits recover static tables and source records, but not the live 16-bit MEG words calculated/copied from SubCPU RAM for each effect/part state.

## What is verified versus what is not

**Verified:** ROM fingerprints and assembly transforms; H8 reset-vector extraction; RuntimeBundle sample/zone catalog integrity; sample-format and block-level AWM2 tests; MEG register-window bounds/read-write tests; MEG DSP code paths execute under neutral test coefficients; CI compilation/tests; Intel AU/VST3/Standalone packaging.

**Not yet verified:** a successful non-zero WAV render from the user's actual RuntimeBundle on the target Mac; factory voice mapping; exact firmware-derived pitch/envelope/filter register values; audible correct QS300 Reverb/Chorus/Variation settings; comparison against a physical QS300.

The MEG unit test selects all four Variation branches using dry-unity and zero-wet coefficients. This verifies that the branches are callable and deterministic under that test image; it does not validate the actual effect algorithms against a factory MEG configuration or hardware capture.

## Remaining work, in priority order

1. Run `qs300_render_probe` on the Intel Mac against the supplied RuntimeBundle and confirm WAV peak/RMS are non-zero with zero SWP00 stream faults. Then listen to the WAV and verify pitch, looping, key-off and stereo behavior.
2. Resolve the `0x0A4000` PCM16-versus-compressed8 overlap and recover a normal descriptor-to-SWP00 setup path from the SubCPU firmware.
3. Trace the QS300 Voice/Element/Key/Velocity dispatch and replace provisional community AWM2 profiles with exact firmware-derived register writes. Complete pitch/tuning and velocity-layer interpretation.
4. Execute or faithfully reproduce the QS300 Main/Sub H8/3002 control logic, including RAM, inter-CPU latches, interrupts and timers.
5. Recover a complete runtime MEG image (64 offset words, 192 constant words and control) from firmware data flow/live-state reconstruction; validate actual Reverb, Chorus and all Variation modes against MAME and hardware.
6. Complete the full 16-sequencer-part + 8-pattern-part model, controller/SysEx behavior, exact voice allocation and factory bank/program mapping.
7. Compare deterministic dry/wet renders with a physical QS300 before claiming hardware-equivalent fidelity. Map the two assignable front-panel controls once their QS300 parameter destinations are known.

Keep ROM dumps and private extracted tables outside the public repository.
