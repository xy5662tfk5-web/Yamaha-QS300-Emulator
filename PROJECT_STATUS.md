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
- Voice-zone probe for selector/program/key/velocity resolution and sample metadata.
- Sample probe against the private real Wave ROM.
- Unit tests for CRC, sample decoding, interpolation, DPCM, out-of-range reads, LFO, filter/mixer processing, one-shot completion and 32-channel scheduling.

## Verified local test results

- CMake Release build: passed without compiler warnings.
- CTest: 1/1 passed.
- AddressSanitizer + UndefinedBehaviorSanitizer build and test: passed.
- Reference Wave ROM: 4,194,304 bytes, CRC32 `4261C0BC`.
- Sample probe decoded representative QS300 catalog entries in compressed8, PCM12 and PCM8.
- Voice-zone probe resolves sample IDs and key/velocity metadata from the supplied community/reference dataset.

These results validate source-data decoding and separate per-channel AWM2 block behavior. They do not establish a correctly mapped factory voice or completed audio output. The community selector map, voice-control profile and full pitch path remain provisional.

## Still not implemented

- Verified QS300 voice/element/zone to exact SWP00 register translator.
- Full QS300 H8 voice/part setup and firmware behavior.
- MEG DSP and downstream effect processing after the 32-channel AWM2 buses.
- Complete pitch/tuning and velocity-layer logic.
- MEG Reverb/Chorus/Variation DSP and runtime coefficient initialization.
- 32-note allocator and complete 24-part MIDI/controller/SysEx behavior.
- Authenticated factory voice bank and hardware A/B verification.
- AUv2, VST3, Standalone and front-panel UI.

## Firmware availability

The currently materialized reference archives include Wave ROM1 and derived catalog/audit data, but not the raw QS300 Main CPU ROM pair or raw 512 KiB SubCPU ROM. Their MAME audit fingerprints are documented. Keep any authorized raw ROM dumps outside public Git.
