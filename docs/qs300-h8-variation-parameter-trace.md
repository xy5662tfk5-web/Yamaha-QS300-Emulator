# QS300 H8 Variation handler — Family C, mode 0, handler 0x22DFE

Source: verified SubCPU ROM `xq056e0.ic09`, raw CRC32 `FF0ED0F9`,
raw SHA-1 `be80b5e7c701db708e435c2c825d562cf20a284e`, normalized with
MAME `ROM_LOAD16_WORD_SWAP`.

## Handler selection

The Voice Common path enters H8 `0x190F6` with the parameter selector in
R0H and handler group in R0L. Group 2 selects the Family-C MEG path. In
mode 0, the algorithm selector at RAM `0x60004F` is resolved through the
22-entry BE32 jump table at ROM `0x72CC2`. Selector values 2–7 and 20–21
route through the `0x19BB8/0x19C1E` branch to handler `0x22DFE`; other
selector values use different effect handlers. The transforms below are
specific to this handler and must not be generalized to all QS300 Variation
types or to Family-C modes 1–3.

The handler prologue at `0x22DFE` takes the parameter sub-ID in R0L and
switches at `0x232EA`. The special `0xFF` entry at `0x22E14` sets RAM
`0x600043`, recursively visits sub-IDs 0, 1, 2, 0x0E, 5 and 7, then clears
the guard. This is an initialization/buffer-build path, not evidence that all
of its intermediate values are immediately written to the physical MEG.

## Sub-ID 1: four constant words

Code path: `0x22EBC` → `0x1F5FE` → `0x27732`.

1. Read the low byte at `0x6002A7` (staged word `0x6002A6`).
2. Execute `SHLL.B` once. This is an 8-bit shift with byte wrap:
   `doubled = (low_byte << 1) & 0xFF`.
3. `0x1F5FE` calculates the unsigned fixed-point conversion
   `floor(doubled * 0x80 / 0x7F)`.
4. The handler applies the same result to four ROM-listed constant indexes
   from `0x72F86`, `0x72F89`, `0x72F8C` and `0x72F8E`:
   `117, 133, 149, 165`.
5. Each one-entry map is passed to constant writer `0x27732`.

The C++ API `family_c_22dfe_parameter1_values()` now reproduces these four
constant-index/value pairs. It intentionally returns calculated values and
does not write the DSP itself.

## Sub-ID 2: two constant words

Code path: `0x22F04` → `0x1BD3A` → `0x27732`.

1. Read the word staged at `0x6002A8`.
2. `0x1BD3A` subtracts `0x40`, multiplies the low word by `0x5E`,
   performs four arithmetic word shifts, then masks to ten bits:
   `((int16)((input - 0x40) * 0x5E) >> 4) & 0x03FF`, with 16-bit wrap
   before the signed shifts.
3. The result is placed at constant indexes read from `0x73057` and
   `0x73056`: `175` and `171`.
4. The handler invokes `0x27732` with the two-entry map beginning at
   `0x73056` (writer order: `171, 175`).

The C++ API `family_c_22dfe_parameter2_values()` exposes the two exact
constant-index/value pairs. Note that this path uses converter `0x1BD3A`
(coefficient `0x5E`), not the separate `0x1BCFE` path (coefficient
`0x7D`) represented by the generic centered transform helper. They must
not be substituted for one another.

## Physical-write guard and remaining boundary

Constant writer `0x27732` checks RAM `0x600043`. When it is nonzero,
the writer exits without issuing its normal register writes. The handler's
`0xFF` initialization path sets this flag while calling the sub-IDs above,
so the resolver's values in that path are intermediate MEG shadow values.
The new C++ methods model the arithmetic and ROM index maps only; they do not
claim the values were committed to the live SWP00 register interface.

This audit does not reconstruct the remaining sub-IDs (0, 3, 5–9, 0x0E),
the Family-C mode 1–3 handlers, or the captured startup/runtime RAM state.
It also does not produce a complete 64-offset / 192-constant MEG image.
