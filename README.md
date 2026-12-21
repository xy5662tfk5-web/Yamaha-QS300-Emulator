# Yamaha QS300 Emulator

An independent macOS-oriented research and development project for a software emulation of the **Yamaha QS300 Music Production Synthesizer**.

The project is intentionally separate from the Yamaha CS1x emulator. The QS300 has its own H8 firmware, voice/control logic, Wave ROM organization, and effect initialization. Shared SWP00 code may be reused only behind a clearly defined interface and with its original third-party license preserved.

## Current status — bootstrap / reference-data validation

This repository seed is the first clean project boundary, not yet an audible QS300 instrument. It contains:

- a native C++17 core and a `qs300_inspect` tool;
- a strict validator for the previously prepared QS300 SWP00 reference bundle;
- the ROM provenance and hardware map recovered from the MAME QS300 driver;
- a staged plan for the original AWM2 → SWP00 audio path, QS300 firmware/control path, effects, and macOS plug-in hosts.

No Yamaha ROM binary, proprietary factory preset bank, or generated audio has been copied into this source tree. Keep dumps you are authorized to use outside Git and point the inspection tool at a local reference bundle.

## Build the bootstrap

Requires CMake 3.20+ and a C++17 compiler.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Inspect the QS300 reference RuntimeBundle (the directory containing `runtime.ini`, `wave1.bin`, `samples.psv`, and `voices.psv`):

```sh
./build/qs300_inspect "/path/to/Yamaha-QS300-MAME-SWP00-Reference"
```

The inspector checks the 4-MiB QS300 Wave ROM fingerprint, parses the sample and voice-zone maps, resolves every sample reference, checks sample spans, and reports the number of voices/elements/zones. It does **not** render sound or claim that the community voice set is the QS300 factory preset bank.

## Planned macOS targets

- Intel macOS x86_64, macOS Monterey 12.7.6 baseline.
- AUv2 for Logic Pro.
- VST3.
- Standalone instrument with audio-device and MIDI-input selection.

The plug-in wrappers are deliberately deferred until the audio engine has a repeatable dry-voice test. No fake or placeholder tone will be presented as an emulated QS300 voice.

## Project rules

1. QS300-specific firmware and parameter translation stay separate from CS1x-specific code.
2. Every ROM is identified by exact size and cryptographic/checksum fingerprint, not filename alone.
3. Distinguish verified data, MAME-derived behavior, community voice metadata, and unverified hypotheses.
4. Do not fabricate Wave ROM2 or missing firmware images.
5. Preserve MAME BSD-3-Clause notices for any SWP00/H8 source adapted from MAME.
6. Do not put ROM dumps or private runtime bundles in Git.

See `docs/` for hardware, ROM provenance, architecture, and the first milestone.

## Sound-engine gap analysis

See [`docs/qs300-sound-engine-gap-analysis.md`](docs/qs300-sound-engine-gap-analysis.md) for the detailed distinction between what is verified and what remains. The first audio milestone is one dry note through the real QS300 Wave ROM and an audited AWM2 zone. The project must support the QS300's 24 parts (16 sequencer + 8 pattern) and 32-note maximum polyphony; the old CS1x experiment's 16-part model is not a substitute.

Important: the Wave ROM is already present in the private reference bundle. The separate CS1x `IC21/NO_DUMP` issue is not a QS300 Wave ROM requirement. The raw QS300 H8 Main/SubCPU ROM bytes are not included in the currently materialized reference archives even though audit fingerprints and derived SubCPU data exist.
