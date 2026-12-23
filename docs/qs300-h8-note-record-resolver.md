# QS300 H8 note-record resolver

Date: 2026-12-24

## Reconstructed 0x06468 path

The firmware routine reads the channel/part state pointer from RAM 0x611558.
It adjusts the current velocity from PartState+0x0C/+0x0D, clamps the result
to 1..127 and writes it back to 0x611565.

The primary note-record map lookup is then:

```
page = PartState[0xC6] >> 1
key  = RAM[0x611564]
entry = BE16(0x3E048 + page*0x100 + key*2)
record = 0x3B6EA + entry
```

The 0xFFFF entry is the firmware's no-record sentinel. All other offsets are
30-byte aligned in the fixed 353-record pool. This component returns the
selected 30-byte record address and metadata bytes 0x10/0x11 without
reinterpreting unknown record fields.

## Secondary 0x6115B6 pointer

The instructions at 0x064F2..0x06588 choose the alternate pointer:

- Global mode 1 and PartState+7 == 1: fixed RAM address 0x2198.
- Global mode 0 and PartState+7 == 1: alias the primary 0x6115CA record.
- Otherwise, alternate key 13..91: PartState+0xC2 + (key-13)*16.
- Otherwise, global mode 1: fixed RAM address 0x2198.
- Otherwise: alias the primary record.

For effect sends, H8 0x1270A uses the primary record only when global mode is
1 and PartState+7 == 1. In other modes it uses the selected secondary pointer.

## Still intentionally unresolved

This resolver requires the already-computed PartState+0xC6 selector byte,
PartState+0xC2 pointer, normalized key, and state flags. The higher-level
routine 0x06E26 builds selector state using PartState+3, the caller's R0L,
global mode and additional mode tables. Their Yamaha-level relation to a
particular factory Voice/Element has not yet been proven. The component
therefore reconstructs the H8 pointer/lookup behavior but does not invent a
Factory Voice → page-selector mapping.
