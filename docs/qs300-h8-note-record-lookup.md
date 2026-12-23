# QS300 H8 note-index → 30-byte sample-record lookup

Date: 2026-12-23

## Verified ROM regions

The normalized QS300 SubCPU ROM contains three contiguous regions:

| Region | ROM range | Layout |
|---|---|---|
| Sample-record pool | `0x3B6EA..0x3E047` | 353 records × 30 bytes |
| Note-index maps | `0x3E048..0x3F747` | 23 pages × 128 BE16 offsets |
| AWM2 Wave descriptor table | begins at `0x3F748` | 1,141 × 16-byte descriptors |

The arithmetic is exact:
- `0x3B6EA + 353×30 = 0x3E048`
- `0x3E048 + 23×0x100 = 0x3F748`

Every map page has 128 16-bit entries. `0xFFFF` means no record; all other values are byte offsets relative to `0x3B6EA`. Every non-empty offset is divisible by 30 and resolves into the 353-record pool.

## H8 lookup sequence

The verified SubCPU H8 code at `0x09F52..0x09F78` performs:

| PC | Operation |
|---:|---|
| `0x09F52` | `MOV.L #0x0003E048,ER2` — map base |
| `0x09F5A` | `MOV.L #0x0003B6EA,ER3` — record pool base |
| `0x09F60` | `MOV.B @(0x6F,ER6),R1L` — reads the selected 8-bit lookup index |
| `0x09F64` | `SHLL.B R1L` — multiply index by two |
| `0x09F66..` | zero-extends the index into ER1 |
| `0x09F6A` | adds the index offset to ER2 |
| `0x09F6C` | `MOV.W @ER2,R1` — reads the big-endian relative record offset |
| `0x09F70` | adds that offset to ER3 |
| `0x09F72` | stores the resolved pointer to RAM `0x6115CA` |

This proves that the lookup index byte is used to select one of 128 entries in a map page, and that the selected 16-bit table value is a byte offset into the 30-byte record pool.

The code at `0x09F52` uses page 0. Other firmware paths calculate a different map-page base by adding a computed offset to `0x3E048`. The selector that chooses a particular page for a given factory Voice/Element/velocity state is not decoded yet. Therefore the implementation API exposes the page number as an opaque selector; it does not label page numbers as programs or elements.

## Pool usage audit

All 23 pages were parsed:
- 1,359 non-empty key-index entries.
- All 353 unique 30-byte records are referenced.
- All non-empty offsets are 30-byte aligned.
- Maximum record index referenced: 352.
- No record slot remains unused.

The 30-byte record is retained raw. The separate verified copy routine at `0x0B21E` loads the pointer from RAM `0x6115CA` and reads offsets `+0x13`, `+0x14`, `+0x16`, `+0x18` and `+0x1A` into the SWP00 parameter shadow at `0x611FA8..0x611FBB`. This is the link from the selected note-index record to the same runtime sample fields copied to SWP00.

Bytes 0–18 and byte 29 are not assigned semantic labels by this reader. Bytes 19–28 are the ten-byte metadata region used by the later sample-copy routine; their complete field semantics are still being traced. An exact comparison found those ten bytes match descriptor bytes 4–13 for 74 records, but the other records must not be forced into that interpretation.

### Observed map-page occupancy

The 23 pages are all distinct 256-byte tables. Occupancy in the original ROM:

| Page | ROM base | Active entries | Key-index ranges |
|---:|---:|---:|---|
| 0–6 | `0x3E048..0x3E648` | 63 each | 25–87 |
| 7 | `0x3E748` | 64 | 25–88 |
| 8 | `0x3E848` | 67 | 35–51, 54, 56, 60–73, 75–108 |
| 9 | `0x3E948` | 46 | 39–84 |
| 10–17 | `0x3EA48..0x3F148` | 72 each | 13–84 |
| 18 | `0x3F248` | 15 | 36–37, 39, 52, 68–73, 84–86, 90–91 |
| 19 | `0x3F348` | 28 | 36–42, 52–62, 68–73, 84–87 |
| 20 | `0x3F448` | 0 | empty |
| 21 | `0x3F548` | 72 | 13–84 |
| 22 | `0x3F648` | 50 | 30, 32, 34–73, 75–82 |

Pages 0–6 have identical occupancy envelopes but their actual table entries are different; all 23 page payloads are distinct. Page 20 is a fully empty page and is retained rather than silently compacting the table. The ranges above are **lookup key indices**, not yet independently identified as MIDI-note ranges.

## C++ implementation

- `include/qs300/swp00_note_record_map.hpp`
- `src/swp00_note_record_map.cpp`
- `tests/qs300_swp00_note_record_map_test.cpp`
- `tools/qs300_note_record_probe.cpp`

`Swp00NoteRecordMap` validates the fixed region boundaries, map sentinel, 30-byte alignment, pool bounds and full use of all 353 records. It retains each record exactly as 30 bytes. The probe accepts ROM directory, map page and key index:

```sh
./build/qs300_note_record_probe /path/to/qs300-roms 0 60
```

The command prints the resolved pool index/address and raw 30-byte record. The map-page selector remains opaque.

## Still open

1. Trace the code that chooses the map page for a factory Voice/Element and the source/meaning of the byte at `ER6+0x6F`.
2. Decode the 30-byte record prefix and the fields consumed by the note-record copy routine.
3. Trace non-zero Element Address Offset, root pitch and the H8 pitch conversion from the factory Element through the sample record to RAM shadow `0x611FC0`.
4. Establish normal playback reachability and render a factory Voice such as CrystaLake using the resulting record and descriptor chain.

This lookup closes a concrete firmware layer, not the entire Voice/Element/velocity dispatch or the final audible factory sound.
