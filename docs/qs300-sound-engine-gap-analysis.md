# QS300 sound-engine gap analysis

Date: 2026-12-22

## Verified data

- The private reference bundle contains the 4 MiB QS300 SWP00 Wave ROM, CRC32 4261C0BC, SHA-1 5286b933976f9e3a9ca82523b8d591b616cf9479.
- The derived catalog contains 1,481 sample records, 12,167 key/velocity zones, 2,213 active elements and 1,088 community/reference voice selectors. These selectors are not an authenticated factory preset-bank dump.
- The supplied raw Main CPU pair, SubCPU ROM and both Wave ROM chips pass the MAME CRC32 and SHA-1 fingerprints. H8 reset vectors resolve to Main CPU 0x001876 and SubCPU 0x000116 after CPU word-swap.
- A 1,201-entry, 16-bit big-endian pitch mantissa curve at SubCPU ROM `0x2D99A` is verified byte-for-byte, including its table SHA-256 and two callers of routine `0x09B14`; an H8/300H indexed word load at `0x09B3A` reads that address. The renderer can load and use the curve after the firmware ROM set is verified. The full routine's branch/exponent edge cases remain under analysis.
- Initial SubCPU code writes directly to SWP00's register window and initializes 32 channel slots. A separate channel-0 diagnostic path is now traced exactly: it loads Wave ROM address 0x07ED0A as packed PCM12, with a 441-sample loop and pitch 0x0800. The decoded loop's strongest DFT component is 1 kHz at 44.1 kHz. This is a diagnostic tone, not a factory voice mapping. The earlier PCM16-at-0x0A4000 / compressed8-overlap claim was based on an incorrect table-byte interpretation and has been withdrawn.
- MAME's src/devices/sound/swp00.cpp contains the reference AWM2 and MEG implementation. The MEG DSP path has now been ported as a host-independent post-AWM2 processor; complete factory runtime coefficient/offset values are still not recovered.

## Implemented in this repository

1. Validated Wave ROM / sample directory parser.
2. Host-independent SWP00 streaming block for PCM16, packed PCM12, PCM8 and compressed8 DPCM, including phase accumulation, interpolation, loops and bounds checks.
3. Community/reference voice-zone parser with sample ID lookup and bank/program/key/velocity selection.
4. Host-independent implementation of per-channel SWP00 AWM2 blocks: envelope, low-pass filter, LFO and mixer/dry/effect-send routing using registers 0x20–0x2f.
5. 32-slot dry MIDI renderer that configures up to four matching elements per note, handles note-on/note-off/voice stealing and sample-rate pitch compensation.
6. Offline qs300_render_probe utility that renders one selected reference voice to a stereo WAV and reports active elements, peak/RMS and stream faults.
7. JUCE plugin MIDI route from sample-accurate MIDI events to the dry renderer. The 3D SVG panel is embedded as a vector resource. RuntimeBundle and raw ROM folders have separate loaders.
8. Firmware ROM loader checks each chip CRC32 and the assembled H8/Wave region fingerprints.
9. MEG indirect register-file mirror for 64 offset words, 192 constant words and control.
10. MAME-derived SWP00 MEG processor with all four Variation variants, Chorus, Reverb, fixed-point LFO and interpolation, and the original delay-buffer sizes. The processor is wired to the renderer's dry/reverb/chorus/variation send buses. `load_meg_registers()` installs the 64/192/control register image; without that image, the processor deliberately passes dry AWM2 through.
11. Read-only H8 diagnostic sample audit: verifies exact SubCPU code windows, eight ROM-table-to-register transfers, Wave ROM fingerprints, and the decoded 1-kHz packed-PCM12 test loop.
12. Firmware pitch-curve loader: validates all 1,201 mantissa words from the verified normalized SubCPU image and applies the curve in note-on pitch-word generation when ROM and RuntimeBundle are both loaded.

The renderer now uses the verified SubCPU pitch mantissa curve when the firmware ROM set is loaded alongside the RuntimeBundle. It still uses a community/reference zone catalog and provisional AWM2 control-register profiles. It is an audible integration/diagnostic path, not a verified Yamaha factory voice engine. The MEG DSP is present and connected, but it remains in dry-bypass in the current plug-in because the RuntimeBundle does not supply a complete firmware-derived MEG offset/constant image.

## Remaining work, in priority order

1. Trace the general QS300 Voice/Element/Key/Velocity dispatch and identify the firmware writer path that turns a selected voice into SWP00 channel registers. The channel-0 test routine is a diagnostic example, not the general voice path.
2. Finish tracing the H8 pitch routine's branch/exponent edge cases and validate the LUT converter against live H8/MAME traces. Derive velocity-layer and key-range transformations through the general voice-dispatch path; replace provisional AWM2 control profiles with firmware-derived writes.
3. Complete H8/3002 execution or a verified firmware-equivalent control layer, including RAM, inter-CPU latches, interrupts and timers.
4. Validate exact 32-channel SWP00 slot lifecycle, key-on/key-off and voice allocation against MAME traces.
5. Recover complete runtime MEG offset/constant words and MEG control from SubCPU/RAM traces, expose a verified profile loader, then validate all four Variation paths, Chorus and Reverb against MAME and hardware.
6. Implement 24 parts (16 sequencer + 8 pattern), MIDI controllers, sustain, pitch bend, SysEx and factory bank/program mapping.
7. Compare deterministic dry and wet renders with a physical unit before claiming hardware-equivalent fidelity.

## New firmware-derived parameter transfer evidence

A 346-byte SubCPU code window at `0x097B8–0x09911` now has a read-only ROM audit. It adds a verified parameter-transfer layer between RAM shadow addresses `0x611FA8–0x611FC3` and a computed SWP00 channel window. Twenty-one direct byte transfers were verified, including pitch, sample start, format/address, loop, decay, level/pan, LFO modulation and reverb/chorus/variation sends. Three additional groups (filter control, one LFO/filter control byte, and attack envelope) use arithmetic or conditional transformations rather than direct copies.

This is a significant step: the renderer can now be compared against a firmware-derived register image rather than only a community/reference voice-zone profile. However, the routine's entry reachability, the calculation of the channel offset in `ER0`, and the upstream code that fills the RAM shadow with selected voice/key/velocity data remain unresolved. Do not promote this block to a complete factory voice translator.

Audit command: `python3 tools/qs300_h8_awm2_parameter_writer_audit.py /path/to/qs300.zip`.

## Pitch and upstream RAM-shadow findings

The pitch path is now connected across two independent firmware traces: the routine at `0x09B14` reads the audited 1,201-entry mantissa curve and its two verified callers store the 16-bit result into RAM `0x611FC0`; the separate parameter-copy block transfers `0x611FC0/FC1` to SWP00 pitch registers `0x0680/0681`. This closes the pitch converter's output-to-SWP00 route, while caller-side units and all exponent/boundary cases remain under analysis.

A second audit inventories 146 direct absolute MOV.B/MOV.W reads and writes in the RAM shadow `0x611FA8–0x611FC3`. It also fingerprints two candidate SubCPU regions (`0x0B220–0x0B26C` and `0x0B8E8–0x0B940`) that copy bytes/words accessed through ER6/ER7 into shadow fields for sample start/loop/address/format data. Their direct entry references are not found by the aligned BSR/JSR/32-bit-pointer scan; normal playback reachability and the identity of the source structures remain unproven. These are evidence of possible upstream population logic, not a recovered factory voice format.

Audit commands:
- `python3 tools/qs300_h8_pitch_audit.py /path/to/qs300.zip`
- `python3 tools/qs300_h8_parameter_shadow_audit.py /path/to/qs300.zip`

## First experimental audible milestone

One community/reference voice selection, one to four matching element zones, the original 4 MiB Wave ROM, SWP00 sample streams and the per-channel AWM2 blocks can render dry stereo through the offline tool and JUCE MIDI path. The MAME-derived MEG processor is now connected after that AWM2 mix, but remains bypassed until its full runtime register image is available. This confirms the experimental sample route only; it does not prove the voice profile, tuning or effects are factory-identical.

See docs/qs300-firmware-analysis.md for raw ROM fingerprints, reset vectors and initial SubCPU SWP00 setup observations.


## Factory Element pitch keyboard tracking (2026-12-26)

The factory Element Pitch Scaling Rate / Center Note pair is now used by the
factory note renderer. The six Yamaha rate codes map to 100%, 50%, 20%, 10%,
5% and 0% keyboard tracking; the Center Note is the pivot around which the
sample-root pitch follows that ratio. The implementation preserves the sample
root/fine tune and Element detune at the pivot, while keeping Note Shift as its
separate existing transposition stage.

Factory ROM parsing now rejects Pitch Scaling Rate codes outside 0..5 and
Center Note values outside the MIDI key range. New deterministic tests cover
all six tracking rates above and below the pivot, the pivot pitch, full
tracking and constant-pitch mode. This closes only the basic keyboard-tracking
conversion; PEG depth/rates, velocity sensitivity and the rest of the H8 pitch
envelope path remain open.
