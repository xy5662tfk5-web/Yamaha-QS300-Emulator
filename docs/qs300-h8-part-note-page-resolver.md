# QS300 H8 MIDI-to-note-page resolver

Date: 2026-12-24

## Verified path joined in C++

The MIDI parser at 0x0241A..0x024F4 reads the status byte and packet trailer.
It converts the channel nibble plus trailer to a normalized index, passes
that through the ROM permutation at 0x38C88, and writes the resulting slot to
0x611561. It also forms the selected PartState pointer:
`0x60C5AE + slot*0x120`, stores it at 0x611558, and writes the normalized
routing index at the selected record's +0x10D.

The later event handler at 0x022CA passes the selected slot (0x611561) to
0x06E26. That routine passes the slot in R0H and the active PartState byte
+3 in R0L to the selector at 0x06916. The selector reads flags +1 and +2
from the indexed record at `0x60C5AE + slot*0x120`.

The new `Swp00H8PartNotePageResolver` joins these already audited pieces:
1. MIDI status + routing trailer -> normalized index -> ROM slot permutation.
2. Selected slot -> one of the 32 0x120-byte PartState records.
3. PartState bytes +1/+2/+3 -> 0x06916 page-selection context.
4. The selected page ID is returned unchanged and can be supplied as the
   literal PartState+0xC6 selector to `Swp00H8NoteRecordResolver`.

The snapshot contains only runtime PartState data. For the selected slot,
the resolver also extracts the exact downstream fields: PartState +0x07,
+0x0C/+0x0D, +0x11..+0x14, +0xC2..+0xC5, +0xE3 and +0x10D. The helper
`populate_note_record_input()` passes the selected page literally and copies
the velocity sensitivity, PartState flag and per-key table pointer into the
H8 note-record input. This closes the machine-level PartState-to-note-record
input join without inventing a MIDI channel-to-Factory-Voice mapping.

The four PartState effect scales remain a separate domain from Voice Common
MEG parameter IDs 7/8. They are exposed as `effect_scales` and are not
derived from Voice Common bytes.

## Confirmed control flow details

- Routing trailer 0x02 or 0x04 selects `(status & 0x0F)+0x10`.
- Routing trailer 0x03 selects normalized index 0x1F.
- Other trailers select `status & 0x0F`.
- The 0x38C88 table is a 32-entry permutation to internal PartState slots.
- State record +3 is the lookup index into 0x39A02/0x39A82/0x39B02.
- Global mode 1 chooses the alternate selector path using record flags +1/+2;
  other modes use the primary selector table.
- The returned page ID is literal; it is not divided by two.

This is a machine-level state resolver. Full audible factory effect parity
still requires the live renderer to provide the correct 32-record PartState
snapshot and the remaining AWM2/MEG state that firmware builds around notes.
