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
