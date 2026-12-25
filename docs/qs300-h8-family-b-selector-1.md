# QS300 H8 Family-B selector-1 power-on expansion

Source: normalized original SubCPU ROM `xq056e0.ic09`, verified against
CRC32 `FF0ED0F9` and SHA-1
`be80b5e7c701db708e435c2c825d562cf20a284e`.

## Correct dispatch family

The H8 dispatcher at `0x190F6` branches on the command group. Group 1
checks the selector in RAM `0x60004E` and, for selector 1, calls
`0x1A11E`. This is the Family-B path, not Family-C: its inputs are read
from the 16-word Family-B auxiliary block at RAM `0x600284`.

The power-on routine writes `0x60004E = 1` at `0x15A8A`. The loader's
Family-B selector resolver returns `image.family_b_selector`, so the host
applier is gated by that field. Family-C mode/selector are independent and
must not be used to choose this handler.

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

The power-on preamble is also applied: `0x60004E=1` selects byte
`0x3F` from table `0x70303`; H8 `0x1BDF2` computes
`(0x0200 * 0x3F) >> 6 = 504`, written to destinations `0x7309F`
and `0x730A2` (indices 96 and 105).

The applier is integrated into factory-profile construction when
`image.family_b_selector == 1`. It applies these exact shadow values to
the MEG register file using the H8 constant and offset writers.

## Explicitly incomplete paths

The H8 initialization at `0x1A1A8..0x1A1D6` also invokes sub-IDs 5 and 7
through `0x1BEBC` and `0x1FE62`. Those branches use additional
double-precision conversion and coefficient tables; they are not yet
ported. The helper `0x28710` called after sub-ID E updates a separate
runtime status byte and is not modeled as a MEG register write.

For this reason the result reports `complete=false`. The integration
reproduces the verified sub-IDs 0, 1, 2 and E, but does not claim a full
Family-B selector-1 MEG image or original-audio parity yet.
