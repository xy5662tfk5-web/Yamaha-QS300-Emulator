# Yamaha QS300 Emulator

Independent C++17 research project for emulating the Yamaha QS300, kept separate from the CS1x project.

## Current state

The repository now includes:

- a reference RuntimeBundle validator and CRC32 utility;
- a host-independent SWP00 sample-stream decoder for PCM16, packed PCM12, PCM8 and compressed8 DPCM;
- a sample probe that reads the private QS300 reference Wave ROM;
- a host-independent SWP00 per-channel AWM2 block model: envelope, low-pass filter, LFO, gain/pan and dry/effect-send routing;
- a voice-zone probe for bank/program/key/velocity selection and Wave ROM sample lookup;
- automated unit tests for sample decoding, interpolation, DPCM, LFO, filter/mixer flow and ROM bounds.

This is still not a complete SWP00 or QS300 audio engine. The AWM2 block code is not yet driven by verified factory voice register profiles, and MEG Reverb/Chorus/Variation DSP is still absent. QS300 H8 firmware behavior, complete MIDI parts, AUv2, VST3, Standalone and UI also remain outstanding.

## Build and test

Requires CMake 3.20+ and a C++17 compiler.

\`\`\`sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
\`\`\`

Inspect a private QS300 reference bundle:

\`\`\`sh
./build/qs300_inspect "/path/to/reference-bundle"
\`\`\`

Probe known sample data:

\`\`\`sh
./build/qs300_sample_probe "/path/to/reference-bundle"
\`\`\`

Resolve a community/reference voice-zone selection:

\`\`\`sh
./build/qs300_voice_probe "/path/to/reference-bundle" 127 0 1 60 100
\`\`\`

The selector namespace in this reference database is private metadata, not a Yamaha factory MIDI bank mapping. Diagnostic pitch values are not verified voice tuning.

## Reference data

The private reference bundle includes a 4 MiB QS300 SWP00 Wave ROM with CRC32 \`4261C0BC\`, 1,481 sample records, 12,167 key/velocity zones and 2,213 active elements. ROM binaries and private RuntimeBundle files are intentionally excluded from this public repository.

## Next milestone

Connect verified QS300 voice data to the streaming block and AWM2 channel registers, including key/velocity zones, pitch, envelope, filter, LFO and mixer settings. Then implement MEG effects and render deterministic dry stereo from a known voice. Do not substitute a sine generator or unrelated sample as a QS300 voice.

See [the sample-stream notes](docs/swp00-sample-stream.md), [the per-channel AWM2 blocks](docs/swp00-voice-blocks.md), [the sound-engine gap analysis](docs/qs300-sound-engine-gap-analysis.md) and [the roadmap](docs/architecture-and-roadmap.md).
