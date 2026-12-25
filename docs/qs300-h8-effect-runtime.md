# QS300 H8 effect runtime facade

Date: 2026-12-24

`Swp00H8EffectRuntime` joins the existing firmware-validated components:

- MIDI status/routing-tag -> one of 32 PartState slots;
- H8 parameter ID -> the real 0x2F444/0x2F644 setter pointer;
- the selected PartState snapshot -> H8 map-page selection;
- map page/key -> the 30-byte sample record and 0x6115B6 pointer branch;
- the per-note H8 branch conditions and ROM dry/wet/correction lookup tables.

The runtime loads from a verified `FirmwareRomSet` or an already normalized
SubCPU ROM image. It does not invent the 32-slot power-on snapshot: the caller
must import a captured/initialized `Swp00H8PartStateSnapshot`. This boundary
is deliberate because startup initialization/default parameter provenance
is still being reconstructed.

The integration test starts with a snapshot whose Reverb scale is 71, computes
the selected factory note attenuation, dispatches H8 parameter 0x5B with value
80 to the MIDI channel/routing-tag-selected slot, and verifies that the next
calculation uses scale 80 and changes the Reverb lookup index. It also checks
that the neighbouring PartState slot is untouched.

This is a cohesive core-side runtime API. It is not yet connected to the JUCE
audio callback or the original QS300 MIDI queue, and it does not model the
unresolved secondary per-key 0x6115B6 RAM payloads. Hardware effect parity
still requires those inputs and a real-device audio comparison.


## Power-on PartState reconstruction

The SubCPU startup sequence at `0x246` calls `0x9B8A` followed by
`0xBDC4`. The new `Swp00H8PartStatePowerOnInitializer` validates those
ROM routines and replays their confirmed writes over a caller-supplied
32-slot baseline snapshot.

* `0x9B8A` clears the secondary 32-entry H8 structure at
  `0x60FDCA` (stride `0x9A`), clears PartState words at offsets
  `0xFC`, `0xFE`, `0x100`, `0x104` and byte `0x106`, and sets
  the associated global counters/markers.
* `0xBDC4` walks all 32 PartState records at `0x60C5AE` with stride
  `0x120`. It sets the confirmed fields `+0xCE..+0xE5`, including
  `+0xD3=0x3C` and `+0xDF/+0xE0/+0xE4/+0xE5=0xFF`. It also prepares
  the secondary record sentinels and the `0x611578`/`0x611F7B` mirrors.

The initializer deliberately **preserves baseline bytes not written by
these routines**. This includes the four note-effect scales at
`+0x11..+0x14`, object mode at `+0xE3`, and routing/mode tag at
`+0x10D`. Those values must come from the H8 RAM baseline and later
MIDI/Program Change processing; they are not inferred from Factory Voice
common bytes. `Swp00H8EffectRuntime::initialize_power_on_part_state()`
exposes this preparation step, but live JUCE MIDI/audio callback integration
still requires an event-driven PartState updater.
