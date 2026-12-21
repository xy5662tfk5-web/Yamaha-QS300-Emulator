# Yamaha QS300 Emulator

Independent C++17 research project for emulating the Yamaha QS300, kept separate from the CS1x project.

## Current state

The repository now includes:

- a reference RuntimeBundle validator and CRC32 utility;
- a host-independent SWP00 streaming-block sample reader for PCM16, PCM12, PCM8 and compressed8;
- a sample probe that reads the private QS300 reference Wave ROM;
- automated tests for sample unpacking, interpolation, DPCM and ROM bounds;
- hardware, ROM provenance, sound-engine gap analysis and roadmap documents.

The sample reader is **not** a complete SWP00 or QS300 audio engine. It does not yet implement voice register setup, envelopes, filters, LFOs, channel mixing, MEG effects, QS300 H8 firmware behavior, MIDI parts, AUv2, VST3 or Standalone hosts.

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

Run the streaming probe against a validated bundle containing `runtime.ini`, `wave1.bin`, `samples.psv` and `voices.psv`:

```sh
./build/qs300_sample_probe "/path/to/reference-bundle"
```

The probe uses a diagnostic pitch value to inspect decoded sample data; it does not establish an authentic factory voice tuning or produce a finished instrument sound.

Resolve a community/reference voice key/velocity zone and show its selected elements and sample records:

```sh
./build/qs300_voice_probe "/path/to/reference-bundle" 127 0 1 60 100
```

The selector namespace in this reference database is private metadata (bank MSB 127, LSB as a zero-based bundle index), not a Yamaha factory MIDI bank mapping. The tool resolves zones and reports source/evidence labels; it does not render a note.

## Reference data

The audited private reference bundle includes a 4 MiB QS300 SWP00 Wave ROM with CRC32 `4261C0BC`, 1,481 sample records, 12,167 key/velocity zones and 2,213 active elements. ROM binaries and private RuntimeBundle files are intentionally excluded from this public repository.

## Next milestone

Recover the QS300 voice-to-SWP00 register setup and implement the remaining per-channel SWP00 blocks. The first audio milestone remains one known QS300 voice rendered as deterministic dry stereo output from the original Wave ROM. Do not substitute a sine generator or placeholder tone.

See [the sample-stream implementation note](docs/swp00-sample-stream.md), [the sound-engine gap analysis](docs/qs300-sound-engine-gap-analysis.md) and [the roadmap](docs/architecture-and-roadmap.md).
