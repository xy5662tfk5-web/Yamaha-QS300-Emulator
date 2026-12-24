# QS300 Voice Common → H8 MEG command map

Date: 2026-12-24

The H8 handler at `0x189D2` reads Voice Common from RAM `0x60FDB2` and
issues nine parameter commands to H8 `0x190F6`.

| Common offset | Width | Staging | Mirror | R0H ID | R0L group | Pre-dispatch |
|---:|---:|---:|---:|---:|---:|---|
| `+0x0F` | byte | `0x60034D` | `0x6002D2` word | 7 | 3 | direct |
| `+0x10` | byte | `0x60034E` | `0x6002D4` word | 8 | 3 | direct |
| `+0x11` | byte | `0x6002CC` word | — | 4 | 3 | direct |
| `+0x14` | BE16 | `0x6002A4` | — | 0 | 2 | `0x28F7C`, selector 0 |
| `+0x16` | BE16 | `0x6002A6` | — | 1 | 2 | `0x28F7C`, selector 1 |
| `+0x18` | BE16 | `0x6002A8` | — | 2 | 2 | `0x28F7C`, selector 2 |
| `+0x1A` | BE16 | `0x6002AA` | — | 3 | 2 | `0x28F7C`, selector 3 |
| `+0x1C` | BE16 | `0x6002AC` | — | 4 | 2 | `0x28F7C`, selector 4 |
| `+0x1F` | byte | `0x6002B6` word | — | 9 | 2 | `0x28F7C`, selector 9 |

The word/byte group-2 values are clamped by H8 `0x28F7C` using a runtime
range table rooted at `0x60003E`. The selector in R0L identifies a parameter
slot; a special selector `0x7F` loops over five staged words. This builder
records the source value, staging address and exact clamp selector; it does
not invent values for the runtime bounds.

`Swp00H8VoiceCommonMegCommandBuilder` consumes the parsed
`FactoryNormalVoice::common_raw` block and emits these nine commands. It
stops before parameter-specific expansion in `0x190F6), `0x19ADE) and
`0x20F94), which calculate/copy the final runtime MEG coefficient and offset
words. No raw Voice Common value is copied directly into the DSP register
image by this step.

These parameters are different from PartState offsets +0x11..+0x14 used by
the per-note dry/Reverb/Chorus/Variation attenuation path.


## Signed runtime range clamp

H8 `0x28F7C` computes the selected lower/upper pair at
`0x60003E + selector*4` and staged word at `0x6002A4 + selector*2`.
The two `CMP.W`/ `BGE` branches perform signed 16-bit comparisons; the
staged value is clamped inclusively. The special selector `0x7F` iterates
the first five staged words and first five range pairs.

The command builder now exposes both the single-slot operation and the
five-slot special operation. It accepts runtime bounds as input and rejects
inverted pairs. It does not infer or fabricate the live limits from static
Voice Common data.
