# Project status

Date: 2026-12-21

## Repository

- Public repository: https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator
- Default branch: `main`.
- ROM dumps and private RuntimeBundle files remain outside Git.

## Implemented

- CMake/C++17 core, GitHub Actions CI scaffold and CRC32 utility.
- Reference RuntimeBundle validator.
- SWP00 streaming-block decoder for PCM16, PCM12, PCM8 and compressed8 DPCM.
- SWP00 per-channel AWM2 blocks: envelope, low-pass filter, LFO and mixer/dry-effect sends (registers 0x20–0x2f).
- One-channel runtime integrating the sample stream and AWM2 blocks.
- 32-channel AWM2 scheduler and dry/effect-send input-bus summation.
- MEG indirect register-file mirror (indexed byte banks, const/offset words and documented zero-read ports); no MEG audio DSP.
- Voice-zone probe for selector/program/key/velocity resolution and sample metadata.
- Sample probe against the private real Wave ROM.
- Tests for CRC, PCM formats, interpolation, DPCM, ROM bounds, LFO, filter/mixer, one-shot completion, timed attack and 32-slot scheduling.

## Verification

- Local CMake Release build and CTest: passed.
- Local AddressSanitizer + UndefinedBehaviorSanitizer build/test: passed on the working tree.
- GitHub Actions Linux build and CTest for the 32-channel runtime commit: passed.
- The follow-up timed-envelope regression test is in a new CI run; macOS runner remains queued.
- Reference Wave ROM: 4,194,304 bytes, CRC32 `4261C0BC`.
- Sample probe decoded representative QS300 catalog entries in compressed8, PCM12 and PCM8.
- Voice-zone probe resolves sample IDs and key/velocity metadata from the community/reference dataset.

These results validate sample decoding and the separate AWM2 channel/runtime logic. They do not establish a correctly mapped factory voice or a completed audio instrument. The community selector map, voice-control profiles and full pitch path remain provisional.

## Still not implemented

- Verified QS300 voice/element/zone to exact SWP00 register translator.
- Full QS300 H8 voice/part setup and firmware behavior.
- MEG Reverb/Chorus/Variation DSP and runtime coefficient initialization.
- Complete pitch/tuning and velocity-layer logic.
- MIDI allocation/voice stealing and complete 24-part controller/SysEx behavior.
- Authenticated factory voice bank and hardware A/B verification.
- Final stereo renderer, AUv2, VST3, Standalone and front-panel UI.

## Firmware availability

The currently materialized reference archives include Wave ROM1 and derived catalog/audit data, but not the raw QS300 Main CPU ROM pair or raw 512 KiB SubCPU ROM. Their MAME audit fingerprints are documented. Keep any authorized raw ROM dumps outside public Git.
