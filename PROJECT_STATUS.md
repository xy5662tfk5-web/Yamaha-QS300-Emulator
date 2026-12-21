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
- MEG indirect register-file mirror; no MEG audio DSP port in this repository.
- Voice-zone and sample probes.
- Tests for CRC, PCM formats, interpolation, DPCM, ROM bounds, LFO, filter/mixer, one-shot completion, timed attack and 32-slot scheduling.
- Python firmware ROM audit utility with MAME fingerprint checks, H8 word-swap and reset-vector extraction.

## Verified firmware input

The supplied `qs300.zip` contains the Main CPU pair, SubCPU ROM, both Wave ROM chips and LCD CGROM. All five required ROM chips and the optional LCD image match the MAME CRC32 and SHA-1 fingerprints exactly. The assembled Main CPU region matches CRC32 `938E8F14` / SHA-1 `094f1a606ac2394a81e07b6cbbc187a997ee1081`; the 4-MiB Wave ROM matches CRC32 `4261C0BC` / SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.

After MAME's per-chip `ROM_LOAD16_WORD_SWAP` transformation, the H8 reset vectors point to Main CPU `0x001876` and SubCPU `0x000116`. The firmware analysis now documents the reachable 32-slot SWP00 reset initialization and a separately referenced channel-0 sample/pan test path (`0x015556`) with left/right wrappers. The latter is not a factory voice mapping: its PCM16 sample address overlaps a descriptor catalogued as compressed8, so the conflict remains explicitly unresolved. A reproducible audit command and evidence notes are in [the firmware analysis](docs/qs300-firmware-analysis.md).

## Verification state

- The firmware audit utility was run against the supplied `qs300.zip`: all required ROM fingerprints, assembled region checks and both reset vectors passed.
- GitHub Actions run `50865109466` for commit `63f3b81` completed the Ubuntu core job successfully; the `macos-13` runner was still queued at the time of the check.
- The firmware audit script was tested locally against the supplied archive. The subsequent firmware-analysis documentation commit `70008bf` needs its own CI result.
- Earlier local CMake Release and ASan/UBSan checks passed for the AWM2 runtime working tree.

These checks validate source ROM identity, the ROM assembly transform and the existing SWP00 sample/channel units. They do not establish an accurately mapped factory voice or a complete audio instrument.

## Still not implemented in this repository

- Full H8 CPU emulation or complete equivalent QS300 Main/SubCPU control logic.
- Verified Voice/Element/Key/Velocity to exact SWP00 register translator and factory-authenticated voice bank.
- Complete pitch/tuning, velocity-layer and per-voice control interpretation.
- Full SWP00 device and MEG Reverb/Chorus/Variation renderer. MAME contains a reference implementation to port; it is not yet in this repository.
- Exact MIDI allocation/voice stealing and complete 24-part controller/SysEx behavior.
- Final stereo renderer, AUv2, VST3, Standalone and front-panel UI.

## Immediate priority

Trace the SubCPU command/dispatch path into the AWM2 register writer, resolve the PCM16-vs-compressed8 address conflict around `0x0A4000`, then recover a normal descriptor-to-SWP00 voice setup. The pan-test sequence is a useful register-level fixture, not the first musical voice. Keep all ROM dumps and private extracted tables outside Git.
