# QS300 H8 note-record resolver

Date: 2026-12-24

## Reconstructed 0x06468 path

The firmware routine reads the active PartState pointer from RAM 0x611558.
It adjusts velocity using PartState+0x0C/+0x0D, clamps the result to 1..127
and writes it back to 0x611565.

The primary note-record lookup is:

```
page = PartState[0xC6]
key  = RAM[0x611564]
entry = BE16(0x3E048 + page*0x100 + key*2)
record = 0x3B6EA + entry
```

The page byte is used literally. H8 zeroes ER5, loads PartState+0xC6 into
R5H, shifts the 16-bit R5 pair right, adds the key, then shifts the 32-bit
ER5 left. Algebraically this yields selector*0x100 + key*2; it does not
divide the selector by two.

The 0xFFFF map entry is the firmware's no-record sentinel. Other offsets are
30-byte aligned in the fixed 353-record pool.

## Secondary 0x6115B6 pointer

The instructions at 0x064F2..0x06588 choose the secondary pointer:

- Global mode 1 and PartState+7 == 1: fixed RAM address 0x2198.
- Global mode 0 and PartState+7 == 1: alias the primary 0x6115CA record.
- Otherwise, RAM 0x611562 is tested for the 13..91 range. If in range,
  the pointer is PartState+0xC2 + (RAM[0x611564]-13)*16. The range gate
  and offset use separate bytes.
- Otherwise, global mode 1: fixed RAM address 0x2198.
- Otherwise: alias the primary record.

For effect sends, H8 0x1270A chooses 0x6115CA only in global mode 1 with
PartState+7 == 1; in every other case it dereferences 0x6115B6. That
secondary pointer may itself alias the primary ROM record, or point to a
separate fixed/per-key runtime record. The resolver reports both the
pointer-selection branch and whether the final effect-send address is
actually the primary ROM record.

The helper calculate_from_primary_record must only be used when
effect_send_source_is_primary_record is true. It rejects cases where the
effective send bytes must be read from secondary runtime memory.

## Still intentionally unresolved

The resolver requires the computed PartState+0xC6 selector, PartState+0xC2
pointer, normalized key and state flags. Higher-level routine 0x06E26 builds
selector state from PartState+3, the caller's R0L, global mode and additional
mode tables. Their Yamaha-level relation to a particular factory Voice/Element
has not yet been proven. The code does not invent a Factory Voice ->
page-selector mapping.