# QS300 factory Normal Voice audio path

Date: 2026-12-24

## Connected in the host renderer

The plug-in now has a factory-voice mode that activates automatically when a
verified QS300 ROM folder is loaded and no community RuntimeBundle is selected.
The right-click panel menu can switch back to this mode after auditioning a
RuntimeBundle.

For each MIDI note, the host renderer:

1. Selects one of the 128 Normal Voice records parsed from the verified QS300
   SubCPU ROM.
2. Applies the factory Element Switch, key-range and velocity-range tests.
3. Resolves each active Element's 14-bit Wave Number and MIDI key into the
   original 16-byte AWM2 descriptor from the same SubCPU ROM.
4. Builds the SWP00 loop address, pre-loop count, loop length, format and phase
   from that descriptor and starts one SWP00 voice channel per active Element.
5. Uses descriptor root key/fine tune, factory Element detune/note shift,
   Pitch Scaling Rate and Center Note, sample-rate correction and the verified
   pitch-bend path to calculate pitch. The documented tracking rates (100%,
   50%, 20%, 10%, 5%, 0%) now control keyboard tracking around Center Note.
6. Mixes the active factory Elements through the existing SWP00 stream,
   envelope/filter/LFO and dry channel mixer.

The factory bank and community/reference bank share the same 32-channel
SWP00 render path. Factory voices therefore no longer appear as names-only
metadata: MIDI note-on starts their actual factory-selected Wave ROM streams.

## CrystaLake full-key SWP00 probe

The ROM-backed `qs300_factory_voice_probe` has an optional `scan-all-keys`
mode dedicated to factory Voice 001 (CrystaLake). Run it after extracting the
verified QS300 ROM set:

```sh
build/qs300_factory_voice_probe /path/to/qs300-roms 1 60 100 8192 scan-all-keys
```

After the normal note-60 smoke test, this mode resolves all 128 MIDI keys,
requires all three enabled Elements at each key, verifies that every active
Element has Address Offset 0, and sends each note through the factory
renderer and SWP00 sample stream. It renders up to 2,048 frames per key,
rejects any SWP00 channel fault, and requires the ten audited Wave descriptors
(1002–1007 and 1065–1068) to have been selected across the sweep.

This checks complete key-split address reachability for CrystaLake; it does
not by itself establish perceptual or cycle-accurate sound fidelity.

## Evidence boundary

The following are now directly connected to the factory note path:
- all 128 parsed factory Normal Voice records;
- each enabled Element's Wave Number, key and velocity window;
- the ROM Wave Number/key-split directory and descriptor sample addresses;
- the verified 4 MiB QS300 SWP00 Wave ROM;
- descriptor root key/fine tune and factory Element detune/note shift;
- documented Yamaha Pitch Scaling Rate / Center Note conversion;
- note-on, note-off, sustain, pitch bend and the shared SWP00 channel path.

The first factory Element-to-SWP00 register translator is intentionally
conservative and labelled provisional. It maps basic filter, LFO, AEG attack /
decay and element/voice level fields into the implemented SWP00 register model.
It does not yet reproduce all Yamaha parameter curves or the complete
H8 per-note PEG/FEG/key-scaling calculations. Factory Element Address Offset
is retained by the parser/resolver but is not yet applied to sample addresses.

The MEG processor is connected after the AWM2 bus mix and factory program
profiles are loaded from the verified SubCPU ROM. The remaining effect work is
to establish complete runtime coefficient/state fidelity and compare the wet
output with MAME and hardware. The current factory Element register translator
is still provisional: PEG/FEG, velocity sensitivity, key scaling for level
and filter, complete AEG stages, pan law and Address Offset are not all
reconstructed. This is not a claim of complete cycle-accurate QS300 emulation.
