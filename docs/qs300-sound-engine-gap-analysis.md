# QS300 sound-engine gap analysis

Date: 2026-12-21

## Verified data

- The private reference bundle contains the 4 MiB QS300 SWP00 Wave ROM, CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.
- The derived catalog contains 1,481 sample records, 12,167 key/velocity zones, 2,213 active elements and 1,088 community/reference voice selectors. These selectors are not an authenticated factory preset-bank dump.
- A 1,201-entry pitch mantissa lookup was verified against the QS300 SubCPU ROM audit; complete H8 tuning/exponent normalization is still missing.
- Static MEG register-index/lookup data exists, but runtime effect coefficients and complete MEG initialization are missing.
- Raw Main CPU and SubCPU firmware images are not present in the currently available materialized archives, although the MAME audit fingerprints are recorded.

## Implemented in this repository

The project now contains a host-independent SWP00 streaming-block sample reader. It decodes PCM16, packed PCM12, PCM8 and compressed8 DPCM; applies the SWP00-style phase accumulator and linear interpolation; handles loop/one-shot state; and rejects out-of-range memory reads.

The sample probe has been executed against the actual private Wave ROM and decoded representative entries from all three formats found in the QS300 catalog (compressed8, PCM12 and PCM8). The diagnostic pitch used by the probe is not a recovered factory voice pitch.

A second diagnostic tool, `qs300_voice_probe`, resolves a selector, MIDI key and velocity against the community AWM2 zone table and displays the matching element/sample records, root key and fine-tuning metadata. A test query for private selector 127/0, program 1, key 60 and velocity 100 returns two matched elements referencing sample descriptor 184. This proves only that the supplied community selector/zone/sample tables are connected and queryable; it does not verify factory program mapping or pitch-register behavior.

## Remaining work, in priority order

1. Recover QS300 Voice/Element/Key/Velocity → SWP00 register setup from the SubCPU and reference data.
2. Implement and test the remaining SWP00 channel blocks: envelope/release, filter sweep, LFO modulation, mixer, pan and effect sends.
3. Recover QS300 note pitch, fine tune, key scaling, velocity layers and voice-level routing.
4. Implement the SWP00 MEG effects path and QS300 Reverb/Chorus/Variation initialization, using firmware-derived data rather than guesses.
5. Implement QS300's 32-note allocation, 24 parts (16 sequencer + 8 pattern), MIDI controllers, bank/program, sustain, pitch bend and SysEx.
6. Validate one known factory voice as deterministic dry stereo output from the original Wave ROM.
7. Add AUv2, VST3, Standalone and the instrument UI after the core renderer is stable.
8. Compare against a physical QS300 before claiming hardware-equivalent fidelity.

## First audible milestone

One known voice, one element, one key/velocity zone, one Wave ROM sample and one MIDI note rendered as deterministic dry stereo output. No synthetic sine fallback or unrelated sample replacement is acceptable.
