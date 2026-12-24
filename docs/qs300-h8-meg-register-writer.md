# QS300 H8 MEG register writer

Date: 2026-12-25

This component models the two firmware routines which copy H8 RAM shadow
words into the SWP00 MEG register window.

## Constant bank — H8 0x27732

- R0L is the byte count, and ER1 points to a byte array of constant indexes.
- Each index selects a 16-bit word in RAM at `0x600064 + 2*index`.
- The physical register address is `0x200 + 2*index`.
- The writer sends the high byte first, then the low byte through the
  firmware's byte-addressed SWP00 writer.
- A nonzero RAM flag `0x600043` bypasses the batch entirely.

## Offset bank — H8 0x27908

- R0L is the byte count, and ER1 points to a byte array of offset indexes.
- Each index selects a 16-bit word in RAM at `0x6001E4 + 2*index`.
- ROM table `0x38C48 + index` selects the base adjustment:
  zero adds nothing, one adds RAM word `0x600054`, and two adds
  RAM word `0x600056`.
- The result is written high byte first to `0x180 + 2*index`.
- The same nonzero `0x600043` guard suppresses physical writes.

The ROM-backed writer class validates the complete 64-byte bias table and
reproduces both batch operations against `Swp00MegRegisterFile`. It is
intentionally a low-level register-write model: it does not invent a missing
PartState/startup snapshot, does not choose which H8 handler should run, and
does not build the complete 64-offset/192-constant image.

The per-effect parameter resolvers can now be applied to a full H8 shadow
snapshot and committed with these firmware-shaped batch writers once their
runtime inputs and handler reachability are established. This commit by
itself does not claim audible Variation parity or a complete QS300 sound
engine.
