# QS300 factory Voice ROM layout

Date: 2026-12-22

## Finding

The supplied MAME QS300 ROM archive contains the factory Normal Voice parameter records.

- SubCPU ROM: `xq056e0.ic09`, 512 KiB, MAME loads it with `ROM_LOAD16_WORD_SWAP`.
- After applying that pairwise byte swap, the compact factory Voice table begins at SubCPU offset `0x64094`.
- The Main CPU name/category index is in `xq320e0.ic24`, word-swapped offset `0x2CF82`.
- 128 records parse sequentially.
- Internal record length: `0x3D + 0x50 * popcount(element_switch_mask) + 1`. This is a 61-byte Common block, 80 bytes per enabled Element, and one zero terminator.
- All 128 terminators are zero and all 128 SubCPU category bytes match the Main CPU table. 126 names match byte-for-byte; the two spelling differences are slot 22 (`AutumnWind` / `AutumnWnd`) and slot 107 (`Dimension` / `Dimenzion`). Yamaha's published list uses `AutumnWnd` and `Dimenzion`.
- Distribution: 2 voices with one element, 23 with two, 40 with three, and 63 with four.

## CrystaLake (factory preset 1)

SubCPU start: `0x64094`; record length: `0x12E` (302 bytes).

Common block:
- Name: `CrystaLake`
- Category: `0x0C`
- Element Switch: `0x07` (Elements 1–3 enabled)
- Voice Level 91; Velocity Sensitivity Depth 80; Offset 48
- Reverb Send 73; Chorus Send 48; Chorus-to-Reverb 0
- Variation Type MSB/LSB `06 00`: Delay L,R
- Play Mode 1: Poly; Portamento off

Element data (Wave Number is decoded as two 7-bit parts):
| Element | ROM offset | Wave Number | Yamaha Wave List name | Note range | Velocity |
|---|---:|---:|---|---|---|
| 1 | `0x640D1` | 215 | Ow Digi 21 | 0–127 | 1–127 |
| 2 | `0x64121` | 227 | Lw Pad 2 | 0–127 | 1–127 |
| 3 | `0x64171` | 227 | Lw Pad 2 | 0–127 | 1–127 |

Selected element parameters:
| Parameter | E1 | E2 | E3 |
|---|---:|---:|---:|
| Note Shift | 0 | +15 | +15 |
| Detune | 0 cent | -5 cent | +7 cent |
| Pitch Scaling Rate code | 0 | 0 | 0 |
| Filter Resonance | 4 | 10 | 10 |
| Filter Cutoff | 127 | 61 | 61 |
| Element Level | 110 | 127 | 127 |
| Pan code | 7 | 0 | 14 |
| AEG Attack | 46 | 22 | 22 |
| AEG Decay 1 | 16 | 63 | 63 |
| AEG Decay 2 | 63 | 63 | 63 |
| AEG Release | 20 | 17 | 17 |

## Internal ROM format is not the MIDI bulk-dump byte layout

Yamaha documents a fixed 381-byte bulk dump: 61-byte Common plus four 80-byte Element slots. The internal factory bank is compact: only enabled elements are stored, followed by a zero terminator. Thus CrystaLake occupies 302 bytes internally (61 + 3×80 + 1). Keep the ROM-native representation separate from any future exporter that expands it to the 381-byte MIDI format.

## Next step

The factory Voice record itself is now located and decoded. The remaining step is to trace Wave Number 215/227 through the AWM2 descriptor directory, determine the actual sample/root-key selection for each element, then follow the firmware parameter conversion into SWP00 registers. This audit does not yet prove the complete sample-selection algorithm or reproduce audio.

## Official Yamaha reference

QS300 Sound Lists and MIDI Data: https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf

See the Preset Voice List (PDF p.1), Wave Number list (p.19), Variation effect list (p.22), and Normal Voice Common/Element parameter tables (pp.51–52).
