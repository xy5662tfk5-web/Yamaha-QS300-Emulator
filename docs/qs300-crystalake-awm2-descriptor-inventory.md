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

## Updated Wave Number resolution (2026-12-23)

The SubCPU Wave Number pointer table and its key-split descriptors are now decoded. Wave Number 215 selects descriptor group 1002–1007; Wave Number 227 selects 1065–1068. These groups provide complete contiguous MIDI key coverage from 0 through 127, including one final 0xFF high-key sentinel per Wave Number.

For CrystaLake the exact intersections are:
- Element 1, WN215: 1002 (0–41), 1003 (42–53), 1004 (54–77), 1005 (78–95), 1006 (96–101), 1007 (102–127).
- Elements 2 and 3, WN227: 1065 (0–80), 1066 (81–101), 1067 (102–108), 1068 (109–127).

The 16-byte descriptor fields and the calculated SWP00 data addresses are independently matched against all 1,141 descriptor rows in `qs300-samples.psv`. The C++ `Swp00WaveDirectory` now implements and validates this lookup.

**Still open:** the factory Element Address Offset is retained raw and not applied; root pitch and pitch-word conversion; H8 voice/element setup and SWP00 register conversion; normal-playback caller reachability. The descriptor table does not independently establish a complete factory playback path.
