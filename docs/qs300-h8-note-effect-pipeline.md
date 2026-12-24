# QS300 H8 note-to-effect pipeline

Date: 2026-12-24

## Joined runtime path

`Swp00H8NoteEffectPipeline` composes the existing independently checked
H8 models in the order used by a MIDI note event:

1. MIDI status byte + routing trailer select one of 32 PartState slots.
2. The selected PartState record's +1/+2/+3 fields select the literal note-map
   page using the H8 page selector tables.
3. The selected page plus MIDI key resolve a 30-byte sample record. The same
   PartState supplies velocity depth/offset, +7 pointer branch flag and the
   +0xC2 per-key table pointer.
4. The note-record result identifies whether H8's effect-send routine uses
   the primary ROM sample record or a secondary alias/runtime record.
5. The selected PartState's raw +0x11..+0x14 scales, +0xE3 object mode and
   +0x10D mode tag are passed to the H8 pre-send branch resolver.
6. If the note has an active expanded object and a supported effect record,
   the fixed-point dry/wet attenuation calculator uses the verified SubCPU
   ROM curves at 0x2E582, 0x2E602 and 0x2F1C3.

The pipeline does not construct a static MIDI-channel-to-Factory-Voice map.
Its PartState input is an explicit 32×0x120-byte runtime snapshot, as in the
H8 firmware. It does not confuse Voice Common MEG parameter IDs 7/8 with the
per-note PartState scales +0x12/+0x13.

## Return semantics

- `note_record_found == false`: H8 encountered the 0xFFFF map sentinel. The
  pipeline returns successfully with no attenuation update.
- `attenuation_values_valid == false`: no wet-send update is called for the
  current branch, e.g. the expanded note object is inactive.
- A selected secondary per-key/fixed RAM record is never replaced with primary
  ROM bytes. The caller supplies its first eight bytes; only offsets +5/+6/+7
  are consumed. Missing bytes cause an explicit error.
- `attenuation_values_valid == true`: H8 branch logic selected a supported
  effect record and the ROM-based dry/reverb/chorus/variation attenuation
  values were calculated.

## Remaining live-renderer work

The pipeline is a core-level firmware model with synthetic-ROM regression
coverage. It is not yet called by the JUCE audio callback. To achieve original
QS300 audible parity, the renderer still needs an authentic live PartState
snapshot lifecycle, H8 expanded-note object flags/state at 0x600372/0x600373,
the unused fields and lifecycle of the secondary 0x6115B6 RAM/per-key object,
and actual MEG effect parameter expansion/routing. Passing these tests verifies the model's dataflow; it does
not prove hardware-identical effect sound.
