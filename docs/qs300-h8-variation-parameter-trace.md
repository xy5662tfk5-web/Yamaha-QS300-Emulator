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

## Sub-ID 0: scalar parameter shadow value

Code path: `0x22EA8` → `0x1F52E` → `0x27732`.

The handler reads the byte at `0x6002A5` and passes it with a pointer to
the one-byte destination map at ROM `0x72F71`. Helper `0x1F52E` reads the
16-bit big-endian scalar LUT at `0x6E6D4`, stages the selected value in
`0x600064 + 2*destination_index`, and calls the one-entry constant writer
`0x27732`. The verified ROM byte at `0x72F71` is `119`.

The C++ API `family_c_22dfe_parameter0_value()` now returns this exact
constant-index/value pair for a staged 0..127 parameter. This captures the
shadow calculation, not a guarantee of physical DSP writes: the writer still
observes the `0x600043` guard.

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

## Sub-ID 3: phase-difference LUT and nine offset words

Code path: `0x22F46` → `0x6F0FE` → `0x1BD76` → `0x27908`.

1. Read the staged word at `0x6002AA` and use it as the 0..127 index into
   the 128-word phase-difference LUT at `0x6F0FE`.
2. Convert the LUT result by multiplying by `0x468F` and applying twelve
   arithmetic 32-bit right shifts (`0x1BD76`). The resulting low word is
   the increment used by the offset calculations.
3. Read two existing words from the offset shadow: the index at `0x7308B`
   and the index at `0x73090`. These are base words, not constants to copy
   from ROM.
4. From the first base, form four values with increments `+1`, `+2`,
   `+0x41` and `+0x42`, using destination indexes from `0x7308C..0x7308F`.
5. From the second base, form another four values with the same increments,
   using destination indexes from `0x73091..0x73094`.
6. Index `0x73090` itself is a ninth offset output. If runtime word
   `0x6002C0 == 1`, its value is
   `((0xFFFF - 0x600056) >> 1) + 1`; otherwise it is zero.
7. A related constant at the index in `0x7309C` is zero when
   `0x6002C0 == 1`, otherwise `0x0200`. The H8 path writes it via
   `0x27732`, then writes the four-plus-five offset groups via `0x27908`.

The C++ API `family_c_22dfe_parameter3_values()` now reproduces the nine
offset shadow values and this auxiliary constant. The caller supplies the
two current base offset words and the `0x6002C0/0x600056` state because these
are runtime RAM values, not ROM constants. The resolver does not fabricate
them or write the physical DSP.

## Sub-ID 9: recovered second wet/dry conversion branch

The Family-C mode-0 sub-ID 9 handler at `0x232BE` calls helper
`0x2569A`. It produces a primary pair and a secondary pair.

**Primary pair — H8 `0x1BE72`:**
- The input parameter is inverted: the handler reads the 129-word
  `0x6EEFA` LUT at index `0x80 - parameter`.
- It converts that LUT word to binary64, multiplies by the ROM constant
  `0x72D42 = 0.707945784` (`0x3FE6A77DEAB3DFE3`) through the H8
  software floating-point multiplier `0x2A148`, then converts the result
  to an integer through `0x29E8C`.
- The same value is staged at `0x730A4` and `0x730A7` (indices 178
  and 184).

**Secondary pair — H8 `0x1BE2A`:**
- The staged 16-bit wet/dry index selects the 129-word LUT at `0x6EEFA`.
- If incoming argument `E0 == 0` and RAM `0x6002D6 == 0`, H8
  arithmetic-shifts that LUT word right once. Otherwise it uses the
  full LUT word.
- `0x1BE2A` selects the Family-C coefficient at
  `0x70312 + 23*0x60004C + 0x60004F`, multiplies the input word by
  the coefficient with low-word semantics, then arithmetic-shifts
  the product six times.
- The result is staged at the ROM-mapped constant indexes
  `0x730A5` and `0x730A8` (indexes 180 and 185).
- For selectors greater than 4 except selector `0x14`, H8 also stages
  the same result at `0x730A6` and `0x730A9` (indexes 181 and 187).

The C++ helpers `family_c_22dfe_parameter9_primary_values()` and
`family_c_22dfe_parameter9_secondary_values()` now reproduce both
arithmetic paths and their destination selection. The clamp limits used
before those transforms are read from the ROM selector map at `0x297C0`
and the 64-byte min/max records at `0x29224`. For Family-C mode 0 and
selector 5, parameter 9 is clamped to `1..127`.

The new `Swp00H8MegFactoryVoiceApplier` composes the clamp, both
sub-ID-9 transforms and H8 conditional writer `0x277A6` against an
existing factory MEG profile. `ReferenceVoiceRenderer::load_factory_bank`
now applies this parameter-9 update to supported Family-C mode-0 voices
before storing their MEG profiles. The applier also reconstructs two cold-start inputs from the ROM initializer
at `0x702B8`, copied by H8 into RAM `0x611C28`: `E0` is byte
`+0x25` (which becomes RAM `0x6002C0` through the `0x1793A` copy),
and the `0x6002D6` state is byte `+0x1A`. In the verified IC09 dump these
are `0x2E` and `0x00`. The renderer uses these ROM-derived defaults
instead of assuming both values are zero. The update guards remain zero
for the factory-profile initialization path; runtime state updates from
system/panel events still need a live bridge. The applier only
processes modes/selectors whose ROM clamp range fits the 0..128 LUT domain. The incoming `E0`
argument is not hard-coded to address `0x6002C0`: the initialization
caller loads it from that RAM word, while normal part dispatch loads it
from the part structure at offset `+0x1D`. Both helpers return shadow
values only; they do not make an audible Variation claim. The conditional writer
`0x277A6` additionally requires both `0x600043` and `0x600349` to be
zero before committing the six-entry map at `0x730A4`.

## Physical-write guard and remaining boundary

Constant writer `0x27732` checks RAM `0x600043`. When it is nonzero,
the writer exits without issuing its normal register writes. The handler's
`0xFF` initialization path sets this flag while calling the sub-IDs above,
so the resolver's values in that path are intermediate MEG shadow values.
The new C++ methods model the arithmetic and ROM index maps only; they do not
claim the values were committed to the live SWP00 register interface.

This audit captures sub-ID 0 and the arithmetic/map for sub-ID 3. The known 0x22E14 initialization recursion calls 0, 1, 2, 0x0E, 5 and 7, but does not call sub-ID 3; no other confirmed caller for the sub-ID-3 case has been established. Sub-IDs 5–9 and 0x0E remain partially reconstructed,
the Family-C mode 1–3 handlers, or the captured startup/runtime RAM state.
It also does not produce a complete 64-offset / 192-constant MEG image.
