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
audio callback or the original QS300 MIDI queue. The address selection for
the secondary per-key 0x6115B6 payload is now reconstructed: H8 reads the
32-bit table pointer at PartState+0xC2, checks alternate key 13..91, and
selects `base + (normalized_key - 13)*0x10`. The pipeline can now consume a
caller-supplied captured 79x16-byte memory block and read send bytes +5/+6/+7
from the selected record. The block itself is not invented or synthesized:
the live runtime caller must still supply the captured H8 object memory for
the relevant PartState pointer. Hardware effect parity still requires that
memory provenance, live JUCE MIDI/audio integration, and real-device
comparison.


## Secondary per-key effect-record addressing

The H8 selection path at `0x06536..0x06560` uses two different key bytes:
`0x611562` gates the inclusive 13..91 branch, while `0x611564` forms the
record offset. It loads the 32-bit table pointer at PartState+`0xC2` and
adds `(normalized_key - 13) * 0x10`. The per-key records are 16 bytes; the
effect-send path reads their bytes +5, +6, and +7 for Reverb, Chorus, and
Variation sends.

H8 routine `0x10800..0x1083A` assigns the PartState+`0xC2` pointer
from a four-object pool: `0x60E9BE + object_index*0x500`, with object
index 0..3. Each object block is `0x500` bytes (80 records of 16 bytes);
the effect-key gate selects the first 79 records for keys 13..91.
`Swp00H8PerKeyEffectRecordMemorySnapshot` captures one complete object
block. `Swp00H8PerKeyEffectRecordResolver` validates the pointer against
that four-block pool, checks that its base matches PartState+`0xC2`, and
checks the selected address against the note resolver's pointer. The
note-effect pipeline uses this snapshot automatically when supplied. If
the block is absent or its base/address does not match, the pipeline rejects
the active secondary-record path instead of fabricating bytes. This pool
ends at `0x60FDBE`; it is distinct from the startup-cleared sidecar array
at `0x60FDCA` (stride `0x9A`).

## H8 per-key effect-send writers

Three H8 parameter handlers write the effect bytes in the per-key object
records. Each copies its packed 16-bit input `R0` to `R5`: `R5L` is the
key and `R5H` is the send value. They require nonzero PartState+`0x07`
and key 13..91, then use the PartState+`0xC2` object pointer and the same
`(key-13)*0x10` record offset as the note reader:

* `0x3A20` writes Reverb to record+`5` and mirrors the value to
  PartState+`0xEE`.
* `0x3A8C` writes Chorus to record+`6`.
* `0x3AEC` writes Variation to record+`7`.

`Swp00H8PerKeyEffectRecordWriter` reproduces those writes against a
caller-owned memory snapshot. It rejects a mismatched PartState pointer and
preserves the H8 no-op gates for a zero PartState flag or an out-of-range key.
The writer accepts the already-decoded H8 `R0` word; mapping external MIDI or
SysEx controller IDs to these handlers remains a separate dispatcher step.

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
