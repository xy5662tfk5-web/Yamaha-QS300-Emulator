# Project status

Date: 2026-12-22

## Repository

- Public repository: https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator
- Default branch: `main`.
- ROM dumps and private RuntimeBundle files remain outside Git.

## Implemented in the current tree

- CMake/C++17 core, GitHub Actions CI scaffold and CRC32 utility.
- Reference RuntimeBundle validator.
- SWP00 streaming-block decoder for PCM16, PCM12, PCM8 and compressed8 DPCM.
- SWP00 per-channel AWM2 blocks: envelope, low-pass filter, LFO and mixer/dry-effect sends (registers 0x20–0x2f).
- One-channel runtime integrating the sample stream and AWM2 blocks.
- 32-channel AWM2 scheduler and dry/effect-send input-bus summation.
- SWP00 MEG byte register-file model: 64 offset words, 192 constant words and the MEG control byte.
- Static QS300 MEG firmware index maps and parameter lookup paths documented; live 16-bit coefficient values are not extracted.
- Voice-zone and sample probes.
- Tests for CRC, PCM formats, interpolation, DPCM, ROM bounds, LFO, filter/mixer, one-shot completion, timed attack, 32-slot scheduling and MEG register byte/word behavior.
- Python firmware ROM audit utility with MAME fingerprint checks, H8 word-swap and reset-vector extraction.
- Python MEG profile audit utility checking all four profile tables, 16 auxiliary byte-index tables and exact SHA-1/range/monotonicity for three word LUTs.
- Python MEG ROM record extractor validating two bounded selector maps and 22 source records (11 per family) by exact SHA-1.

## Verified firmware input

The supplied `qs300.zip` contains the Main CPU pair, SubCPU ROM, both Wave ROM chips and LCD CGROM. All five required ROM chips and the optional LCD image match the MAME CRC32 and SHA-1 fingerprints exactly. The assembled Main CPU region matches CRC32 `938E8F14` / SHA-1 `094f1a606ac2394a81e07b6cbbc187a997ee1081`; the 4-MiB Wave ROM matches CRC32 `4261C0BC` / SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.

After MAME's per-chip `ROM_LOAD16_WORD_SWAP` transformation, the H8 reset vectors point to Main CPU `0x001876` and SubCPU `0x000116`. The firmware analysis documents the reachable 32-slot SWP00 reset initialization and a separately referenced channel-0 sample/pan test path (`0x015556`) with left/right wrappers. The latter is not a factory voice mapping: its PCM16 sample address overlaps a descriptor catalogued as compressed8, so the conflict remains explicitly unresolved.

Static MEG map extraction identifies three register-index profiles plus a fallback, index tables for the SWP00 offset and constant banks, several effect-parameter lookup paths, and the rotary-speaker/tremolo selectors. A new firmware path audit also verifies two selector maps and two ROM record families: 11 records of 72 words and 11 records of 38 words. This recovers the source coefficient/offset words but not their final run-time mapping in every effect state or the internal MEG program image. See [MEG firmware maps](docs/qs300-meg-firmware-maps.md) and [MEG ROM record pools](docs/qs300-meg-rom-records.md).

## Verification state

- The firmware ROM audit passed locally against the supplied `qs300.zip`.
- The preceding firmware-analysis commits passed the Ubuntu core job; macOS-13 was queued at the last check.
- The MEG register-window source and boundary/read-write tests are in commit `f3f08abe6bf5a3637e7c27f5798f126af5c1f8be`; its Ubuntu job passed. The profile/LUT audit utility was run locally against the supplied ROM archive and passed. The new record extractor is checked by `py_compile` in CI and is being verified against the supplied ROM archive locally.

These checks validate ROM identity, the ROM assembly transform, and the modeled register interfaces. They do not establish an accurately mapped factory voice or a complete audio instrument.

## Still not implemented in this repository

- Full H8 CPU emulation or complete equivalent QS300 Main/SubCPU control logic.
- Verified Voice/Element/Key/Velocity to exact SWP00 register translator and factory-authenticated voice bank.
- Complete pitch/tuning, velocity-layer and per-voice control interpretation.
- Full SWP00 device and MEG Reverb/Chorus/Variation DSP renderer. MAME contains a reference implementation to port; it is not yet in this repository.
- Live MEG coefficient extraction from QS300 SubCPU RAM and complete effect-state reconstruction.
- Exact MIDI allocation/voice stealing and complete 24-part controller/SysEx behavior.
- Final stereo renderer, AUv2, VST3, Standalone and front-panel UI.

## Immediate priority

Trace the SubCPU MEG profile/index writers to the RAM values they consume, then trace the SubCPU command/dispatch path into the AWM2 register writer. Resolve the PCM16-vs-compressed8 address conflict around `0x0A4000`, recover a normal descriptor-to-SWP00 voice setup, and render one known dry voice. Keep all ROM dumps and private extracted tables outside Git.
