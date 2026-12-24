# QS300 H8 32-slot PartState effect command bank

Date: 2026-12-24

`Swp00H8PartEffectStateBank` now joins the ROM-verified command dispatcher to
the 32 x 0x120-byte MIDI PartState snapshot used by the note-page/effect pipeline.

## State ownership

- A snapshot is imported as 32 fixed 0x120-byte records.
- The existing H8 PartEffectState model owns the first 0x10E bytes per slot,
  including effect scales +0x11..+0x14, object mode +0xE3 and mode tag +0x10D.
- The final 18 bytes remain opaque and are copied unchanged.
- The ROM-verified parameter handler resolves the exact 0x2F444/0x2F644
  function pointer, then writes only to the selected slot's PartState model.
- Reverb/Chorus immediate and matching-mode refresh results are preserved.

The `dispatch_for_midi_slot()` overload accepts the already-audited MIDI
status/routing-tag mapper and chooses one of 32 slots. The command dispatch
selector `0x611F03` remains a separate input; it is not confused with the
queue routing tag used to pick the PartState slot.

## Boundary

This bank is a core model of the SubCPU PartState memory and H8 parameter
handler. It has fixed-size state and no per-command heap allocation, but the
JUCE callback does not yet instantiate/populate it from the original QS300
SubCPU MIDI queue or execute every returned MEG refresh routine. It therefore
does not claim that the full live audio path now uses these values.
