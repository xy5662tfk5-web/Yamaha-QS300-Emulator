# QS300 sound-engine gap analysis

Date: 2026-12-21

## Verified baseline

- A 4 MiB QS300 SWP00 Wave ROM image is present in the private reference bundle. It is the ordered concatenation of `xq057c0.ic10` and `xq058c0.ic11`; CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.
- The derived AWM2 catalog contains 1,141 descriptors, 1,481 sample records, 2,213 active voice elements and 12,167 key/velocity zones. Structural checks found no unresolved sample IDs or spans outside the 4 MiB Wave ROM.
- The 1,088 mapped voice selectors are community/reference data, not an authenticated Yamaha factory preset-bank dump.
- A 1,201-entry cents-to-mantissa pitch lookup table is verified against the QS300 SubCPU ROM audit. This is not the complete H8 tuning and exponent-normalization path.
- Static QS300 MEG register-index and parameter lookup tables have been extracted. Runtime 16-bit MEG coefficients and a complete initialized MEG state image are not available.
- This project currently has a C++17 scaffold, CRC32 support and a reference-bundle validator. It does not yet contain an SWP00 renderer or produce audio.

## ROM requirement correction

The QS300 MAME machine has a 4 MiB SWP00 Wave ROM region formed by two 2 MiB chips (`xq057c0.ic10`, `xq058c0.ic11`). The separate 512 KiB Wave ROM2 / `NO_DUMP` note from the earlier CS1x experiment is not a QS300 requirement.

The QS300 machine also declares a 2 MiB Main CPU region (two 1 MiB ROMs: `xq055e0.ic04`, `xq320e0.ic24`) and a 512 KiB SubCPU ROM (`xq056e0.ic09`). The currently materialized reference ZIPs contain the complete 4 MiB Wave ROM and derived AWM2/MEG reports, but not those raw Main CPU and SubCPU ROM images. Keep all ROM dumps outside this public repository.

## Remaining work, in priority order

1. Port/adapt the MAME SWP00 device into a host-independent C++ sound core, preserving its BSD-3-Clause notice.
2. Implement the QS300 AWM2-to-SWP00 register translation, sample decoding for compressed 8-bit, 12-bit PCM and 8-bit PCM, sample loops, pitch and interpolation.
3. Recover QS300 H8 voice/part setup and replace provisional per-zone register values with firmware-derived mappings.
4. Implement 32-note allocation and all 24 parts (16 sequencer + 8 pattern), including MIDI controllers, bank/program, sustain, pitch bend and SysEx.
5. Recover MEG initialization, runtime coefficients and Reverb/Chorus/Variation routing.
6. Validate a single dry note through the real Wave ROM before adding AUv2, VST3 or Standalone wrappers.
7. Compare audio against a physical QS300 before claiming hardware-equivalent fidelity.

## First audio milestone

One known voice, one element, one key/velocity zone, one Wave ROM sample and one MIDI note, rendered as deterministic dry stereo output. No sine fallback or substitute sample is acceptable. Until that milestone passes, the project must be described as reference-data validation only, not as an audible QS300 emulator.
