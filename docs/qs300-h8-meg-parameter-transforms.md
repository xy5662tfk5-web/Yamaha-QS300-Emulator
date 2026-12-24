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

## Selector-dependent scales

| Family | ROM base | Entries | H8 selector |
|---|---:|---:|---|
| A | `0x702F6` | 13 | `0x60004D` |
| B | `0x70303` | 15 | `0x60004E` |
| C | `0x70312` | 3 × 23 | `0x60004C` mode, `0x60004F` selector |

The H8 helpers `0x1BDBA`, `0x1BDF2` and `0x1BE2A` multiply the 16-bit input
by the selected byte, keep the low word, then execute six arithmetic
word shifts. C-table address is `0x70312 + mode*23 + selector`.

This module validates ROM size and selector bounds. It does not yet feed
these transformed values into the final MEG coefficient/offset register
image; the remaining parameter-ID dispatch and effect-specific handlers
are still needed. These are exact arithmetic blocks, not a claim that the
full MEG runtime has been reconstructed.
