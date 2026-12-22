# QS300 sound-engine gap analysis

Date: 2026-12-22

## Verified data

- The private reference bundle contains the 4 MiB QS300 SWP00 Wave ROM, CRC32 4261C0BC, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479.
- The derived catalog contains 1,481 sample records, 12,167 key/velocity zones, 2,213 active elements and 1,088 community/reference voice selectors. These selectors are not an authenticated factory preset-bank dump.
- The supplied raw Main CPU pair, SubCPU ROM and both Wave ROM chips pass the MAME CRC32 and SHA-1 fingerprints. H8 reset vectors resolve to Main CPU 0x001876 and SubCPU 0x000116 after CPU word-swap.
- A 1,201-entry pitch mantissa lookup was verified against the QS300 SubCPU ROM; complete H8 tuning/exponent normalization is still under analysis.
- Initial SubCPU code writes directly to SWP00's register window, iterates over 32 channel slots, and fetches setup bytes from SubCPU ROM tables around 0x03f74c. Final register-field meanings and the factory voice-selection path remain under analysis.
- MAME's src/devices/sound/swp00.cpp contains a reference AWM2 and MEG implementation. The MEG model includes internal effects processing; it is not just a register map. This project has not yet ported that DSP path.

## Implemented in this repository

1. Validated Wave ROM / sample directory parser.
2. Host-independent SWP00 streaming block for PCM16, packed PCM12, PCM8 and compressed8 DPCM, including phase accumulation, interpolation, loops and bounds checks.
3. Community/reference voice-zone parser with sample ID lookup and bank/program/key/velocity selection.
4. Host-independent implementation of per-channel SWP00 AWM2 blocks: envelope, low-pass filter, LFO and mixer/dry/effect-send routing using registers 0x20–0x2f.
5. 32-slot dry MIDI renderer that configures up to four matching elements per note, handles note-on/note-off/voice stealing and sample-rate pitch compensation.
6. Offline qs300_render_probe utility that renders one selected reference voice to a stereo WAV and reports active elements, peak/RMS and stream faults.
7. JUCE plugin MIDI route from sample-accurate MIDI events to the dry renderer. The 3D SVG panel is embedded as a vector resource. RuntimeBundle and raw ROM folders have separate loaders.
8. Firmware ROM loader checks each chip CRC32 and the assembled H8/Wave region fingerprints.
9. MEG indirect register-file mirror.

The dry renderer uses a community/reference zone catalog and provisional AWM2 control-register profiles. It is an audible integration/diagnostic path, not a verified Yamaha factory voice engine. Dry AWM2 only is enabled; effect sends are not yet processed by MEG.

## Remaining work, in priority order

1. Validate the current dry renderer's sample start, loop, pitch and tuning behavior against H8 traces and a known hardware recording.
2. Recover exact QS300 Voice/Element/Key/Velocity to SWP00 register writes from SubCPU firmware. Replace the provisional community register profile with firmware-derived writes.
3. Complete H8/3002 execution and QS300 peripheral/interrupt/timer behavior.
4. Validate exact 32-channel SWP00 slot lifecycle, key-on/key-off and voice allocation against MAME traces.
5. Port the full MAME SWP00 path, including MEG Reverb/Chorus/Variation processing, and reconstruct QS300 effect initialization.
6. Implement 24 parts (16 sequencer + 8 pattern), MIDI controllers, sustain, pitch bend, SysEx and factory bank/program mapping.
7. Compare deterministic dry and wet renders with a physical unit before claiming hardware-equivalent fidelity.

## First experimental audible milestone

One community/reference voice selection, one to four matching element zones, the original 4 MiB Wave ROM, SWP00 sample streams and the current per-channel AWM2 blocks can now be rendered as dry stereo through the offline tool and JUCE MIDI path. This confirms the end-to-end experimental sample route only. It does not prove the register profile or tuning is identical to the factory QS300.

See docs/qs300-firmware-analysis.md for raw ROM fingerprints, reset vectors and initial SubCPU SWP00 setup observations.
