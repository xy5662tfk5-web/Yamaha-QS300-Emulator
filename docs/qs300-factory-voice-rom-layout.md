# QS300 factory Voice ROM layout

Date: 2026-12-22

## Finding

The supplied MAME QS300 ROM archive contains the factory Normal Voice parameter records.

- SubCPU ROM: `xq056e0.ic09`, 512 KiB, MAME loads it with `ROM_LOAD16_WORD_SWAP`.
- After applying that pairwise byte swap, the compact factory Voice table begins at SubCPU offset `0x64094`.
- The Main CPU name/category index is in `xq320e0.ic24`, word-swapped chip-relative offset `0x2CF82`. `FirmwareRomSet` assembles `xq055e0.ic04` first and `xq320e0.ic24` second, so the corresponding absolute offset in its 2 MiB `main_cpu` region is `0x12CF82`.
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

## Complete Element field map verified against Yamaha MIDI implementation table

The 80-byte Element offsets used by the ROM parser match Yamaha's published "MIDI Parameter Change table (NORMAL VOICE ELEMENT)", Table 2-4 (printed pp. 51–52). The C++ structure below exposes the documented fields as typed values while preserving the original 80 bytes in `raw`.

| Byte(s) | Parameter | C++ representation / encoding |
|---:|---|---|
| 0x00–0x01 | Wave Number | 14-bit, (first & 0x7F) << 7 | (second & 0x7F) |
| 0x02–0x05 | Note/Velocity Limits | low/high key and velocity |
| 0x06 | Filter Curve | raw 0..1 |
| 0x07–0x08 | LFO Wave / Phase Init | raw |
| 0x09–0x0B | LFO Speed / PLFO Delay / Fade Time | raw |
| 0x0C–0x0E | LFO PMD / FMD / AMD | raw |
| 0x0F–0x10 | Note Shift / Detune | raw - 0x40 |
| 0x11–0x12 | Pitch Scaling Rate / Center | raw |
| 0x13 | Pitch EG Depth | raw |
| 0x14–0x16 | PEG Depth velocity-level / velocity-rate / rate-scaling | signed raw - 0x40 |
| 0x17 | PEG Rate Scaling Center | raw |
| 0x18–0x1B | PEG Rates 1–4 | 4-byte array |
| 0x1C–0x20 | PEG Levels 0–Release | 5-byte array |
| 0x21–0x23 | Filter Resonance / Velocity Sensitivity / Cutoff | raw |
| 0x24–0x27 | Filter Scaling Breakpoints 1–4 | 4-byte array |
| 0x28–0x2B | Filter Scaling Offsets 1–4 | signed raw - 0x3F |
| 0x2C–0x2E | FEG Velocity Level / Velocity Rate / Rate Scaling | signed raw - 0x40 |
| 0x2F | FEG Rate Scaling Center | raw |
| 0x30–0x33 | FEG Rates 1–4 | 4-byte array |
| 0x34–0x38 | FEG Levels 0–4 | 5-byte array |
| 0x39 | Element Level | raw 0..127 |
| 0x3A–0x3D | Level Scaling Breakpoints 1–4 | 4-byte array |
| 0x3E–0x41 | Level Scaling Offsets 1–4 | signed raw - 0x3F |
| 0x42–0x43 | Velocity Curve / Pan | raw |
| 0x44 | AEG Rate Scaling | signed raw - 0x40 |
| 0x45–0x46 | AEG Rate Scaling Center / Key On Delay | raw |
| 0x47–0x4A | AEG Attack / Decay1 / Decay2 / Release Rates | 4-byte fields |
| 0x4B–0x4C | AEG Decay1 / Decay2 Levels | raw |
| 0x4D–0x4E | Address Offset | 14-bit, range 0..0x3FFF |
| 0x4F | Resonance Sensitivity | signed raw - 0x40 (-7..+7) |

Signed fields follow the published offset encodings (for example, the sensitivity fields are centered at 0x40). The parser only performs byte-level decoding. It does not yet implement the H8 runtime transformations that apply scaling, envelopes, filter sensitivity, or Address Offset to SWP00 registers.

Regression coverage includes grouped PEG/FEG arrays, scaling breakpoint/offset arrays, AEG data, a middle 14-bit Address Offset (0x0934), maximum Address Offset (0x3FFF), low-byte-only Address Offset (0x007F), and both Resonance Sensitivity endpoints.

The read-only \`qs300_factory_voice_rom_audit.py\` emits these typed fields for all factory Elements. The companion \`qs300_factory_element_parameter_range_audit.py\` checks each scalar and array against the Yamaha Table 2-4 limits, including the position-dependent breakpoints (00..7C, 01..7D, 02..7E, 03..7F). The supplied ROM has 420 active factory Elements; all checked values pass with zero violations.

Run the range audit with:

\`\`\`sh
python3 tools/qs300_factory_element_parameter_range_audit.py /path/to/qs300.zip
\`\`\`

Official reference: Yamaha QS300 Sound Lists and MIDI Data, Table 2-4, "MIDI Parameter Change table (NORMAL VOICE ELEMENT)", PDF page 52 (printed pp. 51–52): https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf.

## Internal ROM format is not the MIDI bulk-dump byte layout

Yamaha documents a fixed 381-byte bulk dump: 61-byte Common plus four 80-byte Element slots. The internal factory bank is compact: only enabled elements are stored, followed by a zero terminator. Thus CrystaLake occupies 302 bytes internally (61 + 3×80 + 1). Keep the ROM-native representation separate from any future exporter that expands it to the 381-byte MIDI format.

## Next step

The factory Voice record itself is now located and decoded. The remaining step is to trace Wave Number 215/227 through the AWM2 descriptor directory, determine the actual sample/root-key selection for each element, then follow the firmware parameter conversion into SWP00 registers. This audit does not yet prove the complete sample-selection algorithm or reproduce audio.

## Official Yamaha reference

QS300 Sound Lists and MIDI Data: https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf

See the Preset Voice List (PDF p.1), Wave Number list (p.19), Variation effect list (p.22), and Normal Voice Common/Element parameter tables (pp.51–52).
