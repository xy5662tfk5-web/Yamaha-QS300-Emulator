# QS300 H8 MEG parameter fixed-point transforms

Date: 2026-12-24

This module implements arithmetic recovered directly from the normalized
QS300 SubCPU ROM. It keeps raw coefficient tables and conversion routines
separate from the parameter-ID/family dispatch, so it does not assign a
Yamaha effect name where the dispatch context is still incomplete.

## Scalar conversion routines

| H8 entry | Exact operations | Result |
|---|---|---|
| `0x1F5FE` | `MULXU.W` by `0x80`, signed `DIVXS.W` by `0x7F` | `floor(input*128/127)` |
| `0x1F642` | special endpoints `0x7F/0x81`; else signed byte ×512 /127, negate, mask `0x03FF` | 10-bit bipolar word |
| `0x1BCFE` | subtract `0x40`, multiply by `0x7D`, four `SHAR.W`, mask `0x03FF` | 10-bit centered word |
| `0x1BD3A` | subtract `0x40`, multiply by `0x5E`, four `SHAR.W`, mask `0x03FF` | 10-bit centered word |
| `0x1BD76` | multiply by `0x468F`, twelve `SHAR.L` | 32-bit fixed-point result |
| `0x1BD9C` | multiply by `0x70E5`, return signed upper word | signed high-word result |

The shifts match H8 register width. Centered converters use the low 16-bit
product interpreted as a signed word before arithmetic shifts. Floating
point or truncation toward zero for negative values would change outputs.

## Additional ROM lookup tables

The static MEG table audit also identifies three independent big-endian 16-bit
lookup tables, now loaded and bounds-checked by this module:

| Table | Normalized SubCPU ROM | Entries | Audited endpoints |
|---|---:|---:|---:|
| Scalar parameter LUT | `0x6E6D4` | 128 words | 0 .. 886 |
| Phase-difference LUT | `0x6F0FE` | 128 words | 0 .. 500 |
| Wet/dry LUT | `0x6EEFA` | 129 words | 0 .. 512 |

The 129-word wet/dry table is intentionally one entry longer than the two
byte-indexed 128-entry tables. Lookups reject indexes outside their individual
table bounds. ROM loading validates monotonicity and the audited endpoints;
it does not fabricate a linear substitute.

The four coefficient index groups are read from 0x72F97/0x72F9B/0x72F9F/0x72FA3.
The EQ parameter 6/7 route is a source/destination map: low band source
constants 127/126/128 map to destination constants 153/152/154 from ROM
0x72F34/0x72F3A; high band 168/167/169 maps to 156/155/157 from 0x72F37/
0x72F3D. The module exposes those pairings only and does not assume that the
source words should be copied unchanged.
H8 effect selector 0x45 (rotary speaker) uses groups 1–4; selector 0x46
(tremolo) uses groups 1–2. The group method returns only destination constant
indexes. It does not assign values to them until the relevant handler's live
parameters and scaling sequence have been reconstructed.

The static audit also gives these Voice Common variation paths:

- Parameter 2, workspace 0x6002A6: `floor(parameter * 0x80 / 0x7F)`,
  destination constant indexes from 0x72F86, 0x72F89, 0x72F8C and 0x72F8E.
- Parameter 3, workspace 0x6002A8: signed `(parameter - 0x40) * 0x7D`,
  arithmetic shift right by four and mask to ten bits; destination indexes
  from 0x73057 and 0x73056.
- Parameter 4 uses the Phase Difference LUT at 0x6F0FE and ten offset-register
  indexes at 0x7308B.
- Parameter 10 uses the Wet/Dry LUT at 0x6EEFA and six constant-register
  indexes at 0x730A4.

These formulas and index maps are exposed by the transform class. They remain
separate from the final Voice/Element dispatcher until the associated H8 call
sequence is connected.

The scalar table's documented destination is RAM index 119 / SWP00 constant
address `0x2EE`. The wet/dry lookup writes MEG constant indexes
178, 180, 181, 184, 185 and 187 through the separate H8 parameter handler.
The phase-difference table feeds ten offset indexes. The module exposes the
lookup results but does not yet claim that the full effect handler's
intermediate arithmetic and all final register writes are connected.

## Selector-dependent scales

| Family | ROM base | Entries | H8 selector |
|---|---:|---:|---|
| A | `0x702F6` | 13 | `0x60004D` |
| B | `0x70303` | 15 | `0x60004E` |
| C | `0x70312` | 3 × 23 | `0x60004C` mode, `0x60004F` selector |

The H8 helpers `0x1BDBA`, `0x1BDF2` and `0x1BE2A` multiply the 16-bit input
by the selected byte, keep the low word, then execute six arithmetic
word shifts. C-table address is `0x70312 + mode*23 + selector`.

This module validates ROM size, selector bounds and the three audited lookup
tables. It still does not feed every transformed value into the final MEG
coefficient/offset register image: the remaining parameter-ID dispatch and
effect-specific handlers are still needed. These are exact arithmetic and
ROM-table blocks, not a claim that the full MEG runtime has been reconstructed.
