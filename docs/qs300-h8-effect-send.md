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
`0x611C42==0` and `ER6+0xE3!=0x611C43`; otherwise `ER6+0x14` is the lookup
index directly.

## Boundary

This helper consumes already-resolved H8 object values and the selected
30-byte sample-record send bytes. It does not guess which factory
Voice/Element creates that object or which map page and record are selected.
The Factory Voice → per-note record/object wiring must be established before
the helper is used to drive live factory-note wet sends.
