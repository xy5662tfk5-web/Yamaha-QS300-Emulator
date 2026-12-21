# Development architecture and milestones

## Target product

A native software instrument with the QS300's original tone-generator behavior, supporting Intel macOS Monterey, AUv2, VST3, and Standalone. The instrument should accept MIDI notes, controllers, bank/program selection, and expose an editor inspired by the original QS300 panel and display. A full sequencer/pattern workstation UI is a later milestone, after the tone generator is reliable.

## Audio architecture

1. **QS300 data layer** — verify ROM regions, parse the SubCPU-derived AWM2 directory, parse voice/element/key/velocity maps, preserve unknown fields, and label every value by evidence level.
2. **SWP00 sound core** — port/reuse the MAME SWP00 engine behind a host-independent interface, preserving the BSD-3-Clause notice. Verify sample formats, pitch, envelopes, filters, LFOs, voice allocation, and stereo output against test vectors.
3. **QS300 voice/control translator** — recover how the QS300 H8 firmware converts Voice/Common/Element and Part values into SWP00 registers. Do not use CS1x-specific control profiles as substitutes.
4. **MEG effects** — reconstruct QS300-specific initialization and runtime coefficients from the SubCPU firmware and live state. Do not label the static register-index tables as a working effects engine.
5. **MIDI and parts** — implement the documented 16-channel multi-timbral behavior, 32-note polyphony, bank/program selection, controllers, sustain, pitch/modulation, and voice editing.
6. **Plug-in/Standalone hosts** — add AUv2, VST3, and Standalone only after dry audio and deterministic note tests pass.

## Milestone 0 — completed in this seed

- establish a clean QS300 project boundary;
- document MAME hardware and ROM fingerprints;
- add a C++ reference-bundle parser/validator;
- build and run unit tests.

## Milestone 1 — first audible authentic sample path

- port SWP00 streaming, envelope, filter, mixer and AWM2 register behavior to a host-independent core;
- implement a single known voice/element/sample using an audited Wave ROM;
- compare sample bytes, decoded waveform, loop boundaries, pitch, envelope and stereo output with SWP00 reference traces;
- add a reproducible dry-voice render test and WAV checksum/measurement report.

## Milestone 2 — real QS300 voice behavior

- reverse-engineer the H8 voice/part setup routines from `xq056e0.ic09` and `xq055e0.ic04`;
- replace provisional root-pitch/control assumptions with firmware-derived transforms;
- restore factory voice/program names and bank contents where reliable source data exists;
- test velocity layers, key splits, element mixing, pitch envelope, filter envelope, LFO and controller response.

## Milestone 3 — system behavior and effects

- reconstruct the QS300 MEG setup and runtime data path;
- add multi-timbral part state and MIDI behavior;
- compare dry/wet captures against a real QS300 when hardware audio references become available.

## Milestone 4 — product packaging

- AUv2 for Logic Pro;
- VST3;
- Standalone audio/MIDI routing and preset browser;
- QS300-style interface after control mapping is stable.

## Evidence labels

Use these labels in code and reports:

- `verified_rom`: hash/size and source mapping confirmed;
- `mame_implementation`: behavior directly implemented in MAME;
- `firmware_derived`: recovered from QS300 H8 code/data flow;
- `community_voice_data`: user-supplied voice database, not factory-authenticated;
- `measured_hardware`: captured from a physical QS300;
- `hypothesis`: not yet confirmed.

Never silently promote a hypothesis to verified status.
