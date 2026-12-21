# QS300 sound-engine gap analysis

Date: 2026-12-22

## Verified data

- The private reference bundle contains the 4 MiB QS300 SWP00 Wave ROM, CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.
- The derived catalog contains 1,481 sample records, 12,167 key/velocity zones, 2,213 active elements and 1,088 community/reference voice selectors. These selectors are not an authenticated factory preset-bank dump.
- The supplied raw Main CPU pair and SubCPU ROM now pass the MAME CRC32 and SHA-1 fingerprints. H8 reset vectors resolve to Main CPU `0x001876` and SubCPU `0x000116` after the CPU word-swap.
- A 1,201-entry pitch mantissa lookup was verified against the QS300 SubCPU ROM; complete H8 tuning/exponent normalization is still missing.
- Initial SubCPU code writes directly to SWP00's register window, iterates over 32 channel slots, and fetches setup bytes from SubCPU ROM tables around `0x03f74c`. The final register-field meanings and voice-selection path remain under analysis.
- MAME's `src/devices/sound/swp00.cpp` contains a reference AWM2 and MEG implementation. The MEG model includes the re-created internal effects processing; it is not just a register map. This project has not yet ported that DSP path.

## Implemented in this repository

1. A validated Wave ROM / sample directory parser.
2. A host-independent SWP00 streaming block for PCM16, packed PCM12, PCM8 and compressed8 DPCM, including phase accumulation, two-point interpolation, loops and bounds checks.
3. A voice-zone resolver for the supplied community/reference selector space, followed by sample ID lookup and diagnostic reads from Wave ROM.
4. A host-independent implementation of SWP00 per-channel AWM2 blocks: envelope, low-pass filter, LFO and mixer/dry/effect-send routing using register addresses 0x20–0x2f.
5. A one-channel stream/voice runtime and a 32-slot AWM2 scheduler that sums dry/reverb/chorus/variation input buses.
6. A MEG indirect register-file mirror.
7. A standalone Python utility to verify the supplied raw ROM set and extract the transformed H8 reset vectors.

The SWP00 AWM2 block implementation is based on behavior in MAME's `src/devices/sound/swp00.cpp`; MAME BSD-3-Clause notices are retained. These modules are not yet assembled into a complete SWP00 device or driven by a verified factory QS300 voice profile.

## Remaining work, in priority order

1. Recover the exact QS300 Voice/Element/Key/Velocity → SWP00 register writes from SubCPU firmware and trustworthy voice records. Community table values are hypotheses unless supported by independent evidence.
2. Verify sample start/loop address, root-pitch word, fine tuning, pitch accumulator and key-scaling interpretation against H8 code.
3. Validate the 32-channel AWM2 scheduler against MAME traces and implement exact slot lifecycle, key-on and release sequencing.
4. Complete filter/envelope/LFO register semantics and confirm the block-level implementation against MAME reference traces and, when available, hardware.
5. Port the complete MAME SWP00 path, including MEG Reverb/Chorus/Variation processing, and reconstruct QS300 effect initialization from firmware writes.
6. Implement QS300's 32-note allocator, 24 parts (16 sequencer + 8 pattern), MIDI controllers, bank/program, sustain, pitch bend and SysEx.
7. Render one known QS300 voice as deterministic dry stereo output and compare it with a physical unit before claiming hardware-equivalent fidelity.
8. Add AUv2, VST3, Standalone and UI only after the renderer is stable.

## First audible milestone

One known voice, one element, one key/velocity zone, one Wave ROM sample and one MIDI note rendered as deterministic dry stereo output through the original sample stream and per-channel AWM2 blocks. No synthetic sine fallback or unrelated sample replacement is acceptable.

See [firmware analysis](qs300-firmware-analysis.md) for the raw ROM fingerprints, reset vectors and initial SubCPU SWP00 setup observations.
