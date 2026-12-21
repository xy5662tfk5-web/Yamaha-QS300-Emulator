# QS300 sound-engine gap analysis

Date: 2026-12-21

## Verified data

- The private reference bundle contains the 4 MiB QS300 SWP00 Wave ROM, CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.
- The derived catalog contains 1,481 sample records, 12,167 key/velocity zones, 2,213 active elements and 1,088 community/reference voice selectors. These selectors are not an authenticated factory preset-bank dump.
- A 1,201-entry pitch mantissa lookup was verified against the QS300 SubCPU ROM audit; complete H8 tuning/exponent normalization is still missing.
- Static MEG register-index/lookup data exists, but runtime effect coefficients and complete MEG initialization are missing.
- Raw Main CPU and SubCPU firmware images are not present in the currently available materialized archives, although the MAME audit fingerprints are recorded.

## Implemented in this repository

1. A validated Wave ROM / sample directory parser.
2. A host-independent SWP00 streaming block for PCM16, packed PCM12, PCM8 and compressed8 DPCM, including phase accumulation, two-point interpolation, loops and bounds checks.
3. A voice-zone resolver for the supplied community/reference selector space, followed by sample ID lookup and diagnostic reads from Wave ROM.
4. A host-independent implementation of SWP00 per-channel AWM2 blocks: envelope, low-pass filter, LFO and mixer/dry/effect-send routing using register addresses 0x20–0x2f.
5. A one-channel stream/voice runtime and a 32-slot AWM2 scheduler that sums dry/reverb/chorus/variation input buses.
6. Unit tests for interpolation timing, LFO modulation, filter/mixer output, one-shot completion and 32-channel scheduling.

The SWP00 block implementation is based on behavior in MAME's `src/devices/sound/swp00.cpp`; MAME BSD-3-Clause notices are retained. These modules are not yet assembled into a complete SWP00 device or driven by a verified factory QS300 voice profile.

## Remaining work, in priority order

1. Recover the exact QS300 Voice/Element/Key/Velocity → SWP00 register writes from SubCPU firmware and trustworthy voice records. Community table values are hypotheses unless supported by independent evidence.
2. Verify sample start/loop address, root-pitch word, fine tuning, pitch accumulator and key-scaling interpretation against H8 code.
3. Validate the 32-channel AWM2 scheduler against MAME traces and implement exact slot lifecycle, key-on and release sequencing.
4. Complete filter/envelope/LFO register semantics and confirm the block-level implementation against MAME reference traces and, when available, hardware.
5. Implement SWP00 MEG Reverb/Chorus/Variation processing and QS300 effect initialization from recovered runtime coefficients.
6. Implement QS300's 32-note allocator, 24 parts (16 sequencer + 8 pattern), MIDI controllers, bank/program, sustain, pitch bend and SysEx.
7. Render one known QS300 voice as deterministic dry stereo output and compare it with a physical unit before claiming hardware-equivalent fidelity.
8. Add AUv2, VST3, Standalone and UI only after the renderer is stable.

## First audible milestone

One known voice, one element, one key/velocity zone, one Wave ROM sample and one MIDI note rendered as deterministic dry stereo output through the original sample stream and per-channel AWM2 blocks. No synthetic sine fallback or unrelated sample replacement is acceptable.
