# QS300 H8 effect-send conversion

Date: 2026-12-24

## Exact H8 calculations extracted

H8 routine 0x1270A writes four AWM2 attenuation shadows:

| Shadow | Input | Calculation |
|---|---|---|
| Dry `0x611FB6` | `ER6+0x11` | `ROM[0x2E582+index]` or forced `0xFF` from an earlier branch |
| Reverb `0x611FB5` | record `ER1+5`, effective scale R5 | `ROM[0x2E602+H8MulIndex(record,scale)]` |
| Chorus `0x611FB7` | record `ER1+6`, effective scale R4 | same wet LUT, then optional correction |
| Variation `0x611FB8` | record `ER1+7`, E5 scale | mode-dependent wet LUT index, then optional correction |

`H8MulIndex(a,b)` is exactly `MULXU.W`, `SHLL.W`, then `MOV.B R0H`.
The helper emulates the 16-bit word shift and upper-byte extraction, including
wrap semantics; no floating point or linear send curve is substituted.

The dry table at `0x2E582` and wet table at `0x2E602` are each 128 bytes,
monotonically non-increasing from `0xFF` to `0x00` in the verified QS300 ROM.
The two ROM tables happen to contain identical bytes in this image, but are
kept as separate sources in the code. Variation correction is a separate
non-monotonic 128-byte LUT at `0x2F1C3`.

Chorus correction is added with saturation when `0x600373==0`. Variation
correction is added only when `0x611C42!=0`, `ER6+0xE3!=1`, and
`0x600372==0`. Variation sample-record scaling is used only when
`0x611C42==0` and PartState `+0x10D!=0x611C43`; the comparison is not
against PartState `+0xE3`. Otherwise `ER6+0x14` is the lookup index directly.

## Boundary

This helper consumes already-resolved H8 object values and the selected
30-byte sample-record send bytes. It does not guess which factory
Voice/Element creates that object or which map page and record are selected.
The Factory Voice → per-note record/object wiring must be established before
the helper is used to drive live factory-note wet sends.


## PartState effect-scale writers (newly traced)

The pointer in SubCPU RAM `0x611558` identifies the active MIDI PartState.
Four H8 setter entry points write the byte supplied in `R1L` without rescaling
it at these entry points:

| H8 entry | PartState byte | Meaning established by downstream use |
|---:|---:|---|
| `0x02EF2` | `+0x11` | Dry attenuation index/scale |
| `0x02F9A` | `+0x12` | Chorus scale |
| `0x02F22` | `+0x13` | Reverb scale |
| `0x02F8A` | `+0x14` | Variation scale |

The Reverb and Chorus setters also run a conditional update:
- If PartState `+0xE3 == 1`, Reverb calls H8 `0x188D2`, Chorus calls
  `0x18942`.
- Otherwise, a deferred/global-mode refresh runs only when RAM
  `0x611C42 == 0` and PartState `+0x10D == RAM 0x611C43`. Reverb then calls
  `0x17B28`; Chorus calls `0x17B96`; both set the common refresh flag at
  `0x611CD2` and call `0x02A3CA`.
- Dry and Variation setters only store their byte at these entry points.

The four setters are validated against their exact normalized SubCPU ROM
instruction windows by `Swp00H8PartEffectState::load_normalized_subcpu()`.
The C++ state model retains the raw byte values and returns the precise H8
post-write action. It does not pretend those raw scale bytes are always the
effective note-on coefficients.

## Important distinction: Voice Common effect parameters vs PartState scales

The pointer in RAM `0x60FDB2` is used by a separate Voice Common parameter
dispatcher beginning at H8 `0x189D2`. For Common parameter IDs:
- ID `0x0F` reads Voice Common byte `+0x0F`, stores it at `0x60034D`
  and `0x6002D2`, then invokes the MEG parameter loader with parameter ID 7.
- ID `0x10` reads Voice Common byte `+0x10`, stores it at `0x60034E`
  and `0x6002D4`, then invokes the MEG parameter loader with parameter ID 8.
- ID `0x11` reads Voice Common byte `+0x11` and updates workspace
  `0x6002CC` through the same Common-effect parameter path.

These Voice Common bytes are not the PartState bytes at offsets +0x12/+0x13.
They feed separate MEG/Common-effect configuration. The implementation keeps
those two data domains separate.

## Effective note-on scales are branch-dependent

H8 `0x1270A` does not always use the raw PartState values. Before applying
the sample-record multipliers it may set the effective Reverb/Chorus scales
to zero and Variation scale to zero or `0x7F`, depending on:
- PartState `+0xE3` and `+0x10D`;
- RAM `0x611C42` and `0x611C43`;
- the note's expanded object flag at `ER3+0x4A`;
- the selected effect-record pointer (primary `0x6115CA` or secondary
  `0x6115B6`) and that record's Variation byte.

The existing `Swp00H8EffectSendInput` intentionally accepts the *effective*
R5/R4/E5 values after those branches. The PartState model therefore exposes
raw scales and setter actions, but does not substitute them blindly into the
note-on calculator. The upstream branch resolver remains a separate task.


## Exact upstream branch resolver

The preamble at H8 `0x12728..0x128DA` now has a separate C++ branch model:

| Condition | Dry | R5 Reverb | R4 Chorus | E5 Variation | Wet block |
|---|---|---:|---:|---:|---|
| PartState +E3=1, ER3+4A=0 | `0xFF` | 0 | 0 | `0x7F` | skipped |
| PartState +E3=1, ER3+4A!=0 | 0 | PartState +13 | PartState +12 | 0 | runs |
| +E3!=1, 611C42!=0 | dry LUT +11 | PartState +13 | PartState +12 | PartState +14 | when ER3+4A!=0 |
| +E3!=1, 611C42=0, +10D!=611C43 | 0 | PartState +13 | PartState +12 | 0 | when ER3+4A!=0 |
| matching tag, ER3+4A=0 | `0xFF` | 0 | 0 | `0x7F` | skipped |
| matching tag, active object, selected record +7=0 | dry LUT +11 | PartState +13 | PartState +12 | 0 | runs |
| matching tag, active object, selected record +7!=0 | `0xFF` | 0 | 0 | `0x7F` | runs |

H8 selects ER1 from primary `0x6115CA` only when `0x60FDC0==1` and
PartState `+0x07==1`; otherwise it uses secondary `0x6115B6`. When the
secondary pointer aliases the primary map record, ROM bytes are used. When it
points to per-key RAM or fixed address `0x2198`, the caller may supply the
first eight bytes at that address. The branch resolver reads only offsets
+5/+6/+7 from that prefix; all other bytes remain uninterpreted. If the prefix
is absent, the resolver returns an explicit error rather than substituting
primary-record values.
