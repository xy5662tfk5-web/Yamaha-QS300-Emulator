# Factory Voice → SWP00 note playback plan

Date: 2026-12-23

## Implemented path

The C++ FactoryVoicePlaybackResolver now joins two independently validated
runtime readers:

1. FactoryVoiceBank reads the 128 factory Normal Voice records embedded in
   the normalized SubCPU firmware ROM.
2. Swp00WaveDirectory maps each factory Element's Wave Number plus MIDI key
   to the exact 16-byte AWM2 descriptor selected by the firmware's key-split
   directory.

The resolver's resolve(voice_slot, midi_note, velocity, plan, error) API
returns up to four active Elements. Each entry retains the complete decoded
factory Element (including its original 80 raw bytes) and a copy of the
selected AWM2 descriptor.

FactoryVoiceElementPlan::make_stream_config(pitch_word) transfers the
descriptor's sample loop anchor, pre-loop count, loop length, format/control,
and the SWP00 initial phase into Swp00StreamConfig. The pitch word is
explicitly supplied by the caller: the resolver never invents a sample root
pitch or substitutes a generic tuning value.

## Validation

The C++ regression test constructs a 128-Voice synthetic factory bank with the
audited 420-Element geometry and a full 246-group / 1,141-descriptor Wave
directory. It verifies that CrystaLake at MIDI note 60 and velocity 100 resolves
three Elements: Wave Number 215 and two Elements using Wave Number 227. It also
checks the selected key-zone range and the resulting stream address/loop/format
fields.

A separate local scan of the supplied, MAME-fingerprint-verified QS300 ROM
resolved every key inside every factory Element's note range: 48,867
factory-Element/key selections, with no missing Wave Number descriptor. The
factory bank uses 118 distinct Wave Numbers; 52 of its 420 Elements carry a
nonzero Address Offset.

## Explicitly not implemented by this resolver

- H8 conversion from the sample/root pitch and factory tuning fields to the
  actual SWP00 pitch word.
- H8 conversion of PEG/FEG/AEG, velocity curves, filter/key scaling, level,
  pan, LFO and effect sends into the 16-byte AWM2 channel register block.
- Application of nonzero 14-bit Element Address Offset.
- MEG coefficient/offset image selection for the factory Voice's effect setup.
- Real-time voice allocation, multi-part MIDI routing, or rendering through
  this factory plan.

The resolver is a deterministic factory sample-selection layer and a safe
bridge to Swp00SampleStream; it is not yet a complete factory audio renderer.
It deliberately leaves unverified parameters visible instead of masking them
with the community/reference RuntimeBundle.

## End-to-end factory renderer smoke probe

The qs300_factory_voice_probe executable now continues beyond descriptor
selection. It also loads ReferenceVoiceRenderer::load_factory_firmware() and
the 1,201-word firmware pitch curve, selects the requested factory slot, starts
the requested MIDI note and renders 8,192 samples by default (about 186 ms at
44.1 kHz). This checks all 128 per-program MEG profile loads, factory mode,
pitch-curve availability, Element Note On count, active SWP00 channels, channel
fault mask and non-zero output peak.

Invocation:

```sh
build/qs300_factory_voice_probe /path/to/qs300-roms 1 60 100 8192
```

A successful smoke probe requires every resolved Element to start, at least
one active channel and non-zero output, and no SWP00 channel faults. It is a
first-note/render-path check, not a claim of waveform parity with a physical
QS300. Non-zero Element Address Offset is still reported but deliberately not
applied until its H8 transformation is confirmed.