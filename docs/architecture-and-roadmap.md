# Development architecture and roadmap

Status snapshot: 2026-12-22. This document distinguishes code already present from sound behavior that has not yet been validated against the original instrument.

## Target product

A native software instrument emulating the QS300 tone generator, supporting Intel macOS Monterey, AUv2, VST3 and Standalone. The current editor embeds the reconstructed 3D front-panel SVG. A full sequencer/pattern workstation UI remains a later milestone.

## Feature scope decision: no dedicated arpeggiator

The original QS300 documentation does not describe a standalone Arpeggiator mode. Do not add a conventional arpeggiator as if it were part of the original instrument. Repeating and chord-following accompaniment belongs to the original Phrase, Pattern and ABC Auto Bass Chord workflow. The emulator should restore those documented functions instead.

## Audio architecture and current evidence

1. **QS300 data layer — implemented, with a provenance boundary.** The project validates original ROM fingerprints, parses the private RuntimeBundle sample/zone catalog and preserves community/reference selector metadata. The supplied catalog is not an authenticated factory QS300 bank.
2. **SWP00 sound core — implemented as an experimental dry renderer.** The host-independent code includes sample streaming/decoding, AWM2 envelope/filter/LFO/mixer blocks, 32 voice slots, dry stereo output and an offline WAV probe. User listening confirms that the path is audible, but the selected sounds still do not match the expected QS300 timbres. Pitch/control behavior is not yet factory-verified.
3. **QS300 voice/control translator — not complete.** Firmware analysis has located reset initialization, one diagnostic/sample-pan path and table-driven SWP00 writes. The general Voice/Common/Element/Key/Velocity/Part-to-register translator is still missing. CS1x-specific profiles must not be substituted for QS300 behavior.
4. **MEG effects — DSP implementation present; runtime configuration missing.** The MAME-derived SWP00 MEG processor is connected after AWM2 and contains the four Variation paths, Chorus, Reverb and reference delay state. Static firmware index tables and ROM record pools have been extracted. The complete 64-word offset / 192-word constant / control image for live QS300 effect/part state has not been reconstructed, so the renderer intentionally remains in dry bypass until a complete image is loaded.
5. **MIDI and parts — partially implemented.** The current 32-slot renderer and plug-in handle note events, bank/program selection, sustain and basic all-notes/all-sound-off behavior. The full 16 sequencer + 8 pattern-part model, factory mapping, complete controller/SysEx behavior and hardware-exact voice allocation are not complete.
6. **Plug-in/Standalone hosts — built.** The latest CI has successfully built Intel x86_64 AU, VST3 and Standalone targets for macOS 12+, and checked that all three output bundles exist. A successful build is not proof of sound-engine fidelity.

## Milestone status

### Milestone 0 — project foundation: complete

- establish a clean QS300 project boundary;
- document hardware, address maps and ROM fingerprints;
- add the C++ RuntimeBundle parser/validator and ROM audit tools;
- build and run core tests on Ubuntu and Intel macOS.

### Milestone 1 — experimental dry AWM2 path: implementation present; audible but not yet authentic

- implement sample streaming for PCM16, packed PCM12, PCM8 and compressed8;
- implement envelope, filter, LFO, mixer and a 32-slot dry renderer;
- provide an offline 44.1-kHz stereo WAV render probe;
- **still required:** inspect offline probe peak/RMS and stream-fault output, listen for correct pitch/loop/key-off behavior, and compare with a known SWP00 trace or QS300 recording.

### Milestone 2 — authentic QS300 voice behavior: in firmware research

- continue tracing the SubCPU command/dispatch path into the AWM2 register writer;
- use the newly verified channel-0 PCM12/1-kHz diagnostic routine as a known-good firmware-to-SWP00 register-write reference; it does not resolve the general musical voice mapping;
- continue tracing the SubCPU command/dispatch path into the general AWM2 register writer;
- derive exact voice/element/key/velocity setup and pitch/tuning transformations;
- replace provisional community voice control profiles with firmware-derived values and restore factory bank/program mappings from reliable data.

### Milestone 3 — complete system behavior and effects: partially implemented

- reconstruct the live MEG register image and validate the audible effects against MAME/hardware;
- implement full H8/3002 execution or a verified equivalent for Main/SubCPU control, RAM, latches, interrupts and timers;
- implement the 24-part model, complete MIDI controllers/SysEx and hardware-exact allocation;
- restore Phrase, Pattern, ABC and Song modes from original behavior; no separate arpeggiator mode is in scope;
- compare dry and wet renders against a physical QS300.

### Milestone 4 — product packaging: build targets complete; polish and validation ongoing

- Intel AUv2, VST3 and Standalone targets compile in CI;
- complete Logic/Standalone installation and target-machine runtime checks;
- bind the remaining assignable controls to confirmed QS300 destinations;
- add preset browsing only after factory bank/program data is authenticated.

## Evidence labels

Use these labels in code and reports:

- `verified_rom`: hash/size and source mapping confirmed;
- `mame_implementation`: behavior directly ported from the MAME device implementation;
- `firmware_derived`: recovered from QS300 H8 code/data flow;
- `community_voice_data`: user-supplied or community voice database, not factory-authenticated;
- `measured_hardware`: captured from a physical QS300;
- `hypothesis`: not yet confirmed.

Never silently promote a hypothesis or a passing build to verified hardware behavior.
