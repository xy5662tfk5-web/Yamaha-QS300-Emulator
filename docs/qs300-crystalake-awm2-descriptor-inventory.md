# CrystaLake factory Wave Number → AWM2 descriptor inventory

Date: 2026-12-22

## Purpose and evidence boundary

The factory Voice ROM record identifies CrystaLake Elements 1–3 as Wave Numbers 215, 227 and 227. The private QS300 RuntimeBundle's `samples.psv` is derived from the same QS300 SubCPU descriptor directory and provides the corresponding AWM2 descriptor/sample records.

The sample-record values below are firmware-derived descriptors for the QS300 Wave ROM address space. The original RuntimeBundle labels these records `hypothesis` because it was assembled for an experimental cross-model audition and its CS1x bus assumptions are not proven. Do not treat its community `voices.psv` key-zone assignments as the factory QS300 note/root map.

CrystaLake has element Address Offset 0 for all three enabled Elements, so the AO0000 variants are the relevant first candidates. The descriptor table alone does not yet prove which descriptor is selected at each key, the root-key relationship, or the exact H8 register conversion.

## Wave Number 215 — factory Element 1

| Descriptor | Start address | Encoded bytes | Loop anchor | Pre-loop samples | Loop samples | Format | Control |
|---:|---:|---:|---:|---:|---:|---|---:|
| 1002 | 0x3FBA0E | 0x0101 | 0x3FBA0E | 0 | 256 | PCM8 | 0x80 |
| 1003 | 0x3FBB12 | 0x0081 | 0x3FBB12 | 0 | 128 | PCM8 | 0x80 |
| 1004 | 0x3FBB96 | 0x0101 | 0x3FBB96 | 0 | 256 | PCM8 | 0x80 |
| 1005 | 0x3FBC9A | 0x0081 | 0x3FBC9A | 0 | 128 | PCM8 | 0x80 |
| 1006 | 0x3FBD1E | 0x0041 | 0x3FBD1E | 0 | 64 | PCM8 | 0x80 |
| 1007 | 0x07ED0A | 0x0298 | 0x07ED0A | 0 | 441 | PCM12 | 0x40 |

## Wave Number 227 — factory Elements 2 and 3

| Descriptor | Start address | Encoded bytes | Loop anchor | Pre-loop samples | Loop samples | Format | Control |
|---:|---:|---:|---:|---:|---:|---|---:|
| 1065 | 0x23B7DF | 0x2FDC | 0x23BF5C | 1918 | 10334 | compressed8 | 0xDB |
| 1066 | 0x36B716 | 0x34AA | 0x36B7DE | 200 | 13281 | PCM8 | 0x80 |
| 1067 | 0x38FAA6 | 0x6743 | 0x38FADA | 52 | 26382 | PCM8 | 0x80 |
| 1068 | 0x07ED0A | 0x0298 | 0x07ED0A | 0 | 441 | PCM12 | 0x40 |

## Descriptor address-offset variants

The descriptor-derived sample catalog also has address-offset variants for Wave Number 227:

| Descriptor | Address Offset | Adjusted start address |
|---:|---:|---:|
| 1065 | 0x0054 | 0x23B833 |
| 1065 | 0x0080 | 0x23B85F |
| 1066 | 0x0054 | 0x36B76A |
| 1066 | 0x0080 | 0x36B796 |
| 1067 | 0x0054 | 0x38FADA |
| 1067 | 0x0080 | 0x38FADA |

The factory CrystaLake Element records carry address offset 0, not 0x54 or 0x80. Thus the zero-offset descriptor forms are the initial candidates for this voice.

## Next firmware trace

1. Find the AWM2 directory lookup keyed by the 14-bit Wave Number.
2. Recover the descriptor sub-selection rule that uses the MIDI note (and determine whether root note is stored in the descriptor or derived).
3. Confirm whether one Wave Number selects one descriptor per note range, multiple alternatives, or a composite sample group.
4. Trace the chosen descriptor fields into the RAM shadow and SWP00 registers.
5. Validate all three CrystaLake Elements at low, middle and high notes before enabling factory presets in the renderer.

Do not treat the community `voices.psv` rootKey/key-zone data as factory truth.
