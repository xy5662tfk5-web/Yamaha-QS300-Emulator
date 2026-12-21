# Project status

Date: 2026-12-21

## Repository

- Public repository: https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator
- Default branch: `main`.
- ROM dumps and private RuntimeBundle files remain outside Git.

## Implemented

- CMake/C++17 core and GitHub Actions CI scaffold.
- CRC32 utility and reference RuntimeBundle validator.
- Host-independent SWP00 streaming-block reader: PCM16, PCM12, PCM8 and compressed8 DPCM.
- SWP00-style fractional position accumulator, linear interpolation, loop handling and sample bounds checking.
- `qs300_sample_probe` for inspection of actual private QS300 Wave ROM sample entries.
- `qs300_voice_probe` for bank/program/key/velocity zone resolution and element-to-sample lookup in the community reference map.
- Automated unit tests for PCM unpacking, interpolation, DPCM and bounds rejection.

## Verified local test results

- CMake configure/build: passed.
- CTest: 1/1 passed.
- AddressSanitizer + UndefinedBehaviorSanitizer build and test: passed.
- Probe read actual QS300 sample entries:
  - compressed8: `qs300-sample-0179-ao0000`;
  - PCM12: `qs300-sample-0191-ao0000`;
  - PCM8: `qs300-sample-0314-ao0000`.
- Reference Wave ROM: 4,194,304 bytes, CRC32 `4261C0BC`.

The probe's pitch is diagnostic, not a recovered QS300 factory pitch. These checks validate the sample-data path only; they do not establish a correctly tuned voice or an audible instrument.

## Still not implemented

- QS300 voice/key/velocity zone to exact SWP00 register translator.
- Full QS300 H8 voice/part setup and firmware behavior.
- Envelope, release, filter, LFO, channel mixer and effect-send behavior.
- Full MEG Reverb/Chorus/Variation DSP and runtime coefficient initialization.
- 32-note allocator and complete 24-part MIDI/controller/SysEx behavior.
- Authenticated factory voice bank.
- Deterministic dry stereo voice renderer and hardware comparison.
- AUv2, VST3, Standalone and front-panel UI.

## Firmware availability

The currently materialized reference archives contain Wave ROM1 and derived catalog/audit data, but not the raw QS300 Main CPU ROM pair or raw 512 KiB SubCPU ROM. Their MAME audit fingerprints are documented. Keep any authorized raw ROM dumps outside public Git.
