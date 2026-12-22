# QS300 MEG firmware register maps

Source: the normalized QS300 SubCPU ROM `xq056e0.ic09` (CRC32 `FF0ED0F9`, SHA-1 `be80b5e7c701db708e435c2c825d562cf20a284e`). The static extraction records index/lookup relationships. It does not contain the 16-bit coefficient values calculated or copied from live SubCPU RAM at run time.

## Profile dispatch and source tables

The firmware's profile dispatcher is at `0x027FF2`. The extracted maps identify three indexed profiles and a fixed fallback:

| Profile | Offset-index table | Constant-index table | Offset entries | Constant entries | Global MEG control write |
|---|---:|---:|---:|---:|---|
| Variant 0 | `0x72E39` | `0x72E0C` | 27 | 45 | Not observed |
| Variant 1 | `0x72E70` | `0x72E54` | 10 | 28 | Not observed |
| Variant 2 | `0x72EC9` | `0x72E7A` | 27 | 79 | Yes |
| Fallback | None | `0x72EE4` | None | 23 | Not observed |

The ROM tables contain register **indices**, not complete register values. The SubCPU resolves each index to a SWP00 byte address (offset bank begins at `0x180`; constant bank begins at `0x200`) and writes a 16-bit value through the register writer.

### Variant 0

Offset indices:
`0–8, 11–13, 16–18, 21, 23–24, 28–35, 63`.

Constant indices:
`27–36, 41–51, 56–59, 69–72, 81–84, 89–94, 98–103`.

### Variant 1

Offset indices:
`9, 10, 14, 15, 19, 20, 22, 25–27`.

Constant indices:
`9, 10, 26, 37, 40, 52, 55, 60–66, 73–80, 95–97, 104–106`.

### Variant 2

Offset indices:
`36–62`.

Constant indices:
`109–187`.

The firmware writes the global MEG control register `0x04` for this profile.

### Fallback

Constant indices:
`1–8, 12–15, 17–24, 88, 189, 190`.

No offset-index table was identified for the fallback profile.

## Extracted effect parameter paths

The static audit identifies lookup tables and data-flow paths for effect parameters. The current extraction has not recovered the resulting runtime coefficient words.

| Parameter path | Workspace word | Converter / lookup | Destination indices |
|---|---:|---|---|
| Parameter 2 (LFO / AM depth) | `0x6002A6` | Converter `0x01F5FE`; `floor(parameter × 0x80 / 0x7F)` | `117, 133, 149, 165` |
| Parameter 3 (PM depth) | `0x6002A8` | Converter `0x01BCFE`; signed scaling then 10-bit mask | `175, 171` |
| Parameter 4 (phase / offset) | `0x6002AA` | 128-entry LUT at `0x6F0FE`; index table at `0x7308B` | `58, 40, 41, 51, 52, 59, 45, 46, 56, 57` |
| Parameters 6–7 (EQ) low band | — | Source `0x72F34`, destination map `0x72F3A` | `153, 152, 154` |
| Parameters 6–7 (EQ) high band | — | Source `0x72F37`, destination map `0x72F3D` | `156, 155, 157` |
| Parameter 10 (wet/dry) | `0x6002B6` | 129-entry LUT at `0x6EEFA`; index table at `0x730A4` | `178, 180, 181, 184, 185, 187` |

Additional static lookup data:
- Scalar parameter LUT: 128 big-endian 16-bit entries at `0x6E6D4`, monotonic, range 0–886, destination constant index 119 (SWP00 byte address `0x2EE`).
- Phase-difference LUT: 128 entries at `0x6F0FE`, monotonic, range 0–500.
- Wet/dry LUT: 129 entries at `0x6EEFA`.

Exact SHA-1 fingerprints of the normalized big-endian lookup-table byte ranges:
- Scalar parameter LUT: `4d164356bad00694204cd9271498596bd0ca547b`.
- Phase-difference LUT: `a95f81f640ee75d4a16c90013a2ea2f13c062446`.
- Wet/dry LUT: `cf609c896a8dfc5b632e44037d3c1648db3602ad`.

These hashes are enforced by `tools/qs300_meg_profile_audit.py`, together with exact profile-index lists, auxiliary index tables, range and monotonicity checks.

The static coefficient-register groups are:

| Group | Index-table location | Constant indices | SWP00 byte addresses |
|---|---:|---|---|
| 1 | `0x72F97` | `114, 113, 111, 115` | `0x2E4, 0x2E2, 0x2DE, 0x2E6` |
| 2 | `0x72F9B` | `124, 123, 122, 125` | `0x2F8, 0x2F6, 0x2F4, 0x2FA` |
| 3 | `0x72F9F` | `139, 138, 137, 140` | `0x316, 0x314, 0x312, 0x318` |
| 4 | `0x72FA3` | `144, 143, 142, 145` | `0x320, 0x31E, 0x31C, 0x322` |

Two effect-specific selector paths are identified:
- selector `0x45`: rotary speaker handler at `0x028AEE`, using coefficient groups 1–4;
- selector `0x46`: tremolo handler at `0x028B34`, using coefficient groups 1–2.

## ROM-resident selector and coefficient/offset records

The SubCPU also has two selector-driven ROM data paths. The loader reads a selector from RAM `0x60004D` and looks up one byte at `0x38BD2 + selector`, or reads `0x60004E` and looks up at `0x38BDF + selector`. These are bounded tables: Family A is 76 bytes; Family B is 63 bytes. Family B is exactly Family A bytes 13–75, an overlapping view of the same ROM range. Both maps return only record IDs `0–10`.

The returned ID selects one of two word-record layouts:

| Family | ROM record formula | Bytes | 16-bit words | Structural word groups |
|---|---|---:|---:|---|
| A | `0x70B94 + ID × 0x90` | 144 | 72 | 45 + 27 |
| B | `0x70DD4 + ID × 0x4C` | 76 | 38 | 28 + 10 |

The record groups structurally correspond to the coefficient/offset bank index-list sizes. Exact record hashes, nonzero counts and a local read-only word extractor are documented in [QS300 SubCPU MEG ROM record pools](qs300-meg-rom-records.md). The two physical record ranges overlap in ROM address space and must be treated as distinct logical layouts.

Important correction: an earlier exploratory 256-byte read ran past the actual selector-table boundaries into adjacent ROM data. It suggested 58 record IDs, which was incorrect. The verified selector arrays are only 76 and 63 bytes long and identify 11 records each.

## Writer routines

- `0x027732`: constant-index writer.
- `0x027908`: offset-index writer.
- `0x027F7A`: global MEG control writer.
- `0x027FF2`: MEG profile dispatcher.
- `0x01A01E`: Variant-2 clear path.
- `0x0282F0` and `0x0283DE`: common constant-clear routines.

The SWP00 MEG interface stores offset words at byte addresses `0x180–0x1FF`, coefficient words at `0x200–0x37F`, and control at `0x004`. Even byte offsets write/read the high byte; odd offsets write/read the low byte. The project models this byte register interface and now runs a MAME-derived SWP00 MEG processor after the AWM2 mix. `Swp00MegProcessor::load_registers()` accepts a complete 64-offset / 192-constant / control image. The reference renderer stays in dry-bypass until that image is available; the static ROM maps below do not on their own prove the runtime values.

## Evidence boundary

The extraction establishes index maps, lookup relationships and several effect-parameter data-flow paths. The MEG DSP itself is now ported and connected, but the extraction still explicitly reports:
- `runtime_values_extracted = false`;
- `complete_meg_image_extracted = false`.

Actual 16-bit MEG values depend on live QS300 SubCPU RAM and current effect/part state. Do not fabricate coefficients from the index tables, and do not treat this as a complete MEG program dump. The MAME SWP00 MEG source remains the behavioral DSP reference and its BSD-3-Clause notice is retained in `licenses/MAME-BSD-3-Clause.txt`.
