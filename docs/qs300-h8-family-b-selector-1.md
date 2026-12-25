# QS300 H8 Family-B selector-1 power-on expansion

Source: normalized original SubCPU ROM `xq056e0.ic09`, verified against
CRC32 `FF0ED0F9` and SHA-1
`be80b5e7c701db708e435c2c825d562cf20a284e`.

## Correct dispatch family

The base Family-B MEG profile is loaded separately by `0x190F6` and
`0x1A09E`. The runtime effect dispatcher at `0x19B18` checks the
Family-B command group and global algorithm mode `0x60004E`; when the
mode equals 1 it calls `0x1A11E`. This is the Family-B path, not
Family-C: its inputs are read from the 16-word Family-B auxiliary block
at RAM `0x600284`.

The power-on routine writes `0x60004E = 1` at `0x15A8A`. This is the
**Family-B algorithm mode**, not the ROM-selected Family-B profile selector.
The power-on descriptor at `0x702E0` is type `0x41`, index `8`; the
selector map at `0x6FFD2 + 8` resolves that descriptor to
`image.family_b_selector = 12`. The subsequent record map at
`0x38BDF + 12` resolves record ID 1. The auxiliary record comes from
`0x724C2 + 12*0x20 = 0x72642`; its first four words are
`12, 32, 64, 0`. Word 14 (RAM `0x6002A0`) is zero. The two values
must not be confused: the applier is gated by `image.family_b_mode == 1`,
while `image.family_b_selector` chooses the auxiliary parameter and MEG
record. Family-C mode/selector are independent.

## Inputs and ROM routes

The Family-B auxiliary block is copied to `0x600284`. These fields therefore
map to `Swp00MegFirmwareImage::auxiliary.family_b`:

- `0x600285`: low byte of word 0 — scalar LUT index for sub-ID 0.
- `0x600287`: low byte of word 1 — input for sub-ID 1.
- `0x600288`: word 2 — input for sub-ID 2.
- `0x60028A`: word 3 — phase LUT index for sub-ID E.
- `0x6002A0`: word 14 — special-offset branch flag.

Power-on global offset-bias state is initialized by H8 routine `0x15984`:
`0x600054 = 0x6A34` and `0x600056 = 0x83F2`.

## Implemented selector-1 paths

The applier currently reproduces these power-on sub-IDs:

1. **Sub-ID 0** — scalar lookup from `0x6E6D4`, destination index from
   `0x72F70` (index 9).
2. **Sub-ID 1** — byte shift of `0x600287`, then H8 helper `0x1F5FE`,
   which calculates `floor(value * 0x80 / 0x7F)`; destinations from
   `0x72F82..0x72F84` (three constant words).
3. **Sub-ID 2** — H8 `0x1BD3A`, the signed 16-bit
   `(input - 0x40) * 0x5E >> 4` conversion with ten-bit masking;
   destinations from `0x73054..0x73055`.
4. **Sub-ID E** — phase LUT `0x6F0FE`, H8 multiply/shift helper
   `0x1BD76`, first base offset from `0x73081`, four first offsets from
   `0x73082..0x73085`, special second base from `0x73086`, four second
   offsets from `0x73087..0x7308A`, and auxiliary constant destination
   `0x7309B`. Offset writes use the ROM bias map at `0x38C48`.

For the actual factory power-on descriptor, selector 12 selects auxiliary
words at `0x72642`:
`[12, 32, 64, 0, 0, 28, 64, 46, 64, 127, 40, 68, 10, 0, 0, 0]`.
This produces scalar LUT index 12 (value 72), sub-ID 1 input 32
(shifted/scaled result 64), sub-ID 2 input 64 (result 0), phase LUT index
0 (ROM value 0; `0x1BD76` result 0), and special-offset flag 0.

The power-on preamble is also applied: mode `0x60004E=1` selects byte
`0x3F` from table `0x70303`; H8 `0x1BDF2` computes
`(0x0200 * 0x3F) >> 6 = 504`, written to destinations `0x7309F`
and `0x730A2` (indices 96 and 105).

The applier is integrated into factory-profile construction when
`image.family_b_mode == 1`, independent of the ROM-selected
`image.family_b_selector`. For the verified power-on ROM, that selector
is 12. The loader now keeps both representations of offset data:
`image.offset_shadow` contains the raw H8 RAM `0x6001E4` words, while
`image.registers` contains the SWP00 image after the per-index bias from
`0x38C48`. The effect applier reads its phase bases from the raw shadow;
writer `0x27908` then adds the bias once when committing the result.

### Sub-ID 5 — mode-2 double-precision curve conversion

The power-on mode-1 dispatcher enters sub-ID 5 at `0x1A1F2` with
R0H=2, R1L from Family-B auxiliary word 5 and R1H from word 6. For the
factory selector-12 record these are 28 and 64. The H8 helper
`0x1BEBC` reads binary32 curve values from `0x6E9FC + 4*R1L` and
`0x6EA2A + 4*R1H`, multiplies them with the binary32 helper
`0x2A25E`, and forms three binary64 ratios:

```
v0 = (1 + A*B) / (1 + A)
v1 = (A*B - 1) / (1 + A)
v2 = (1 - A)   / (1 + A)
```

The H8 finalizer `0x1E24A` scales each ratio by 128, uses the
zero-check at `0x2A12A` to choose the half-step branch, and converts it
to a ten-bit value. For these nonzero factory values the executed path
subtracts `0.5`; negative results remain signed two's-complement words.
`0x1FE62` writes the three values to destinations at `0x72F31..0x72F33`.
For the verified factory inputs, ROM values are A=0.0356340371 and B=1.0;
the resulting signed 10-bit values are `127, 905 (-119), 118`, written to constant indexes
`64, 63, 65`. This high-R1H path is implemented and tested in the applier.

For R1H below `0x40`, H8 instead reads the alternate B curve from
`0x6EAFA + 4*(0x4C-R1H)`, equivalent to shared curve-table index
`128-R1H`. That path swaps the A/product temporary slots, producing:

```
v0 = (1 + A)   / (1 + A*B)
v1 = (A - 1)   / (1 + A*B)
v2 = (1 - A*B) / (1 + A*B)
```

A regression case with R1H=32 and B[96]=0.75 produces signed 10-bit
words `128, 904, 120` at constant indexes `64, 63, 65`. The zero-ratio
case retains H8's special +0.5 half-step; nonzero ratios use -0.5.

Sub-ID 7 (mode 3) also commits three coefficients through `0x72F2E`;
it does not write five destinations.

## Explicitly incomplete paths

The H8 mode-1 path also invokes sub-ID 7 at caller `0x1A25A..0x1A28A`.
For the factory selector-12 auxiliary record, it passes R0H=3, R0L=1,
R1L=46 and R1H=64 to `0x1BEBC`, then calls `0x1FE62` with destination map
`0x72F2E`. This specific path commits **three** coefficients, not five:
`0x1E624..0x1E6B2` writes them to the first three dynamic indexes
`[0x4A, 0x49, 0x4B]` and mirrors them to fixed SWP00 constant words
`0x600356`, `0x600358`, `0x60035C`. The subsequent `0x1FE62` copy maps
those three values to indexes `[0x3D, 0x3C, 0x3E]` (61, 60, 62).

For this factory call, the ROM curve inputs are A=0.2929231822
(binary32 at `0x6E9FC + 4*46`) and B=1.0 (binary32 at
`0x6EA2A + 4*64`). The mode-3 branch at `0x1C4E6..0x1C5F4` first forms
three binary32 intermediate values:

```
t0 = (B + A) - (1 + A) = 0
t1 = (A - B) - (1 + A) = -2
t2 = (1 - A) - (1 + A) = -2*A ~= -0.5858464241
```

The mode-3 finalizer scales the first two values by 128 and the third by
512. The first two use a zero-dependent half-step (add 0.5 for an exact
zero, otherwise subtract 0.5); the third subtracts 0.5. H8 helper
`0x2A00A` truncates these values toward zero and the result is masked to
ten bits. For the factory inputs the three pre-correction values are
`0.5`, `-256.5`, and approximately `-300.4533691`, producing
`0`, `-256`, and `-300` (ten-bit words `0`, `768`, `724`).
The residuals computed by `0x1E418..0x1E4D6` are both zero for the first
two coefficients, so the carry-correction branch at `0x1E4E8..0x1E61E`
does not adjust either value. The resulting words are committed through
`0x72F2E` to constant indexes `61, 60, 62`.

Sub-ID 7 supports both curve branches. For R1H at or above `0x40`,
the mode-3 intermediates are:

```
t0 = (B + A) - (1 + A)
t1 = (A - B) - (1 + A)
t2 = (1 - A) - (1 + A)
```

For R1H below `0x40`, H8 obtains B from the alternate curve table and
preserves a different binary32 operation order:

```
t0 = (1 + A) - (B + A)
t1 = (A - 1) - (B + A)
t2 = (B - A) - (B + A)
```

The factory values A=0.2929231822, B=1.0 yield intermediate values
`0, -2, -0.5858464241`; after the H8 128/512 quantizer the ten-bit words
are `0, 768, 724` at indexes `61, 60, 62`. The alternate table test
uses R1H=32 and B[96]=0.75 to exercise the negative residual carry
(`31, 801, 724`), and R1H=31 with B[97]=1.29999995 to exercise the
positive carry (`986, 729, 724`). The carry selector compares the signed
residuals using the H8 float comparison helpers, not absolute magnitudes.

Both sub-ID 5 and sub-ID 7 now support the high and low R1H branches.
For the verified factory selector-12 descriptor, R1H=64 selects both
high branches and the applier reports `result.complete=true`. The
helper `0x28710` called after sub-ID E updates a separate runtime status
byte and is not itself a MEG register write. A complete Family-B MEG
register image does not establish full original-audio parity: AWM2
playback and runtime DSP/effect behavior still require independent
validation.
