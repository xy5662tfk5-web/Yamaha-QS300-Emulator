# Project status

Date: 2026-12-21

## Repository

- Public GitHub repository initialized: https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator
- Default branch: `main`.
- Bootstrap source and documentation committed.
- ROM binaries and private reference RuntimeBundle files are excluded from Git.

## Project boundary

- Independent QS300 project, kept separate from the Yamaha CS1x emulator.
- Target: QS300 tone-generator emulation first; Intel macOS AUv2, VST3 and Standalone later.

## Created in bootstrap

- CMake/C++17 project and GitHub Actions CI scaffold.
- CRC32 implementation and unit test.
- Private reference RuntimeBundle inspector.
- QS300 ROM provenance and MAME hardware-map notes.
- Detailed sound-engine gap analysis and first-audio milestone.

## Existing reference data (outside Git)

- 4 MiB QS300 SWP00 Wave ROM image, CRC32 `4261C0BC`.
- 1,141 AWM2 descriptors, 1,481 sample records, 2,213 active elements and 12,167 key/velocity zones.
- Nine reference banks / 1,088 mapped community voices.
- 1,201-entry verified pitch mantissa lookup table.
- Static QS300 MEG register-index/lookup audit.

## Not implemented

- SWP00 real-time/offline renderer in this project.
- QS300 AWM2-to-SWP00 register translator.
- Complete pitch/tuning, velocity, envelope/filter/LFO and note allocation behavior.
- Factory-authenticated QS300 voice/element bank.
- Runtime MEG coefficient extraction and initialized effect engine.
- QS300 H8/3002 host firmware execution or complete equivalent control logic.
- 24-part MIDI behavior and complete controller/SysEx handling.
- AUv2, VST3, Standalone wrappers and front-panel UI.

## Raw firmware availability

The currently materialized reference ZIPs include the Wave ROM and derived catalog/audit files, but not the raw QS300 Main CPU ROM pair or raw 512 KiB SubCPU ROM. Their MAME audit fingerprints are documented. The raw firmware images are needed for further H8 disassembly/boot-level work and must stay outside public Git.

## Verification

- Bootstrap CMake configure/build and CTest: passed in the preparation environment.
- Reference-bundle structural validation: passed.
- GitHub Actions CI for the first remote push: queued at the time of this status update.
- Audio rendering: not implemented; no audible QS300 sound is claimed.
