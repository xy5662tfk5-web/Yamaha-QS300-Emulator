# Yamaha QS300 Emulator

Independent C++17 research project for emulating the Yamaha QS300, kept separate from the CS1x project.

## Current implementation

- CMake/C++17 core, CRC32 and private RuntimeBundle validation.
- SWP00 streaming-block decoder for PCM16, packed PCM12, PCM8 and compressed8 DPCM.
- Sample and voice-zone probes for the private reference Wave ROM and community AWM2 zone map.
- Per-channel AWM2 blocks: envelope, low-pass filter, LFO, gain/pan and dry/effect sends (registers 0x20–0x2f).
- A one-channel runtime joining the sample stream and AWM2 blocks.
- A 32-slot AWM2 scheduler that sums dry, reverb, chorus and variation input buses.

This is not yet a complete QS300 instrument. The 32-slot layer is an AWM2 input mix, not a MIDI allocator or full 24-part sequencer engine. MEG Reverb/Chorus/Variation DSP (the register mirror is not the DSP), verified QS300 voice-register setup, full pitch/tuning, H8 firmware behavior, AUv2, VST3, Standalone and UI remain outstanding.

## Build and test

Requires CMake 3.20+ and a C++17 compiler.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Inspect a private QS300 reference bundle:

```sh
./build/qs300_inspect "/path/to/reference-bundle"
```

Probe sample formats and decoded data:

```sh
./build/qs300_sample_probe "/path/to/reference-bundle"
```

Resolve a community/reference voice-zone selection:

```sh
./build/qs300_voice_probe "/path/to/reference-bundle" 127 0 1 60 100
```

The voice selector namespace is private metadata, not a Yamaha factory MIDI bank mapping. Diagnostic pitch values are not verified factory voice tuning.

## Reference data

The private reference bundle includes a 4 MiB QS300 SWP00 Wave ROM with CRC32 `4261C0BC`, 1,481 sample records, 12,167 key/velocity zones and 2,213 active elements. ROM binaries and private RuntimeBundle files are intentionally excluded from this public repository.

## Next milestone

Recover exact QS300 voice-to-SWP00 register setup, then render one known voice as deterministic dry stereo from the original Wave ROM. MEG comes after a verified AWM2 path. Do not substitute a sine generator or unrelated sample as a QS300 voice.

See [sample-stream notes](docs/swp00-sample-stream.md), [per-channel AWM2 blocks](docs/swp00-voice-blocks.md), [32-channel core](docs/swp00-device-core.md), [sound-engine gap analysis](docs/qs300-sound-engine-gap-analysis.md) and [roadmap](docs/architecture-and-roadmap.md).
