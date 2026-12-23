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

## H8 map-page selector and page-base calculation

A second H8 routine in the same SubCPU ROM shows how one family of execution paths selects a map page and constructs the dynamic map base. The code window `0x0691E..0x069CF` has SHA-1 `4ca7205ad63983ff2dc5353562198d9780a24fdb`.

Three adjacent 128-byte ROM tables participate:

| Table | ROM offset | Values found | Observed role |
|---|---:|---|---|
| Class dispatch | `0x39A02` | 0–9 | Intermediate class/index lookup; not a map-page ID table |
| Selector table A | `0x39A82` | 10–17, 21 | Candidate selector bytes written to RAM `0x61165A` |
| Selector table B | `0x39B02` | 18–20 | Candidate selector bytes written to RAM `0x61165A` |

Non-default entries are sparse:
- Class table: indices 8→1, 16→2, 24→3, 25→4, 32→5, 40→6, 48→7, 56→9, 127→8; all other entries are 0.
- Selector table A: index 1→21, 8→11, 16→12, 24→13, 25→14, 32→15, 40→16, 48→17; all other entries are 10.
- Selector table B: index 0→18, index 1→19; all other entries are 20.

H8 instructions read the class table at `0x693C`, selector table A at `0x6954`, selector table B at `0x6972`, and a fixed final byte at `0x6984`. The resulting selector values are stored in RAM `0x61165A` at PCs `0x695E`, `0x697C` and `0x698C`. The table reads are verified; the upstream state/selector logic and what the indices represent are not yet fully decoded.

At PC `0x69B2`, the routine loads the selector from RAM `0x61165A` into R3. The verified instruction sequence at `0x69B8..0x69C7` then:
1. sets R3 high word to `0x0080`;
2. uses `MULXU.W` to multiply the selector's low word by `0x0080`;
3. sign-extends the 16-bit result and shifts it left once;
4. adds `0x3E048`;
5. stores the resulting page base to RAM `0x61165C` at PC `0x69CA`.

The resulting formula is:

```
map_page_base = 0x3E048 + selector * 0x100
```

The pointer at `0x61165C` is subsequently read at PCs `0x6A66`, `0x6B32` and `0x6DCA`, confirming that the calculated map base is reused. Selector values observed in tables A/B are 10–21, which are in range for the 23-page map. This does **not** prove that those tables are the only paths to all map pages: page 0 is also used by a separate routine with a fixed base, and the origins of pages 1–9 and 22 remain to be traced.

Reproduction: `python3 tools/qs300_h8_map_page_selector_audit.py /path/to/qs300.zip`. The read-only audit verifies the ROM fingerprint, code-window SHA-1, each 128-byte table hash, instruction bytes, selector value ranges and the page-base calculation. It does not attach semantic labels such as Program, Voice or Element to the table indices.

## Selector tables and dynamic map-page base

The SubCPU ROM has a second H8 path that prepares a dynamic note-record-map page pointer. The code window `0x0691E..0x069CF` has SHA-1 `4ca7205ad63983ff2dc5353562198d9780a24fdb`.

Three adjacent 128-byte tables are read by this routine:

| Table | ROM offset | Values and observed shape |
|---|---:|---|
| Intermediate class dispatch | `0x39A02` | values 0–9; 119 entries are 0, with sparse values 1–9 |
| Selector table A | `0x39A82` | values 10–17 and 21; 120 entries are 10 |
| Selector table B | `0x39B02` | values 18–20; 126 entries are 20 |

Specific non-default entries:
- `0x39A02`: index 8→1, 16→2, 24→3, 25→4, 32→5, 40→6, 48→7, 56→9, 127→8.
- `0x39A82`: index 1→21, 8→11, 16→12, 24→13, 25→14, 32→15, 40→16, 48→17.
- `0x39B02`: index 0→18 and index 1→19; all remaining entries are 20.

Verified ROM reads:
- PC `0x693C` reads from `0x39A02 + ER3` into R2L.
- PC `0x6954` reads from `0x39A82 + ER3` into R2L.
- PC `0x6972` reads from `0x39B02 + ER3` into R2L.
- PC `0x6984` reads the fixed byte at `0x39B81`, which is 20.
- The resulting selector is extended and written to RAM `0x61165A` at PCs `0x695E`, `0x697C` and `0x698C`.

At PC `0x69B2`, the H8 loads the selector from RAM `0x61165A`. The instruction sequence at `0x69B8..0x69C7` sets the high half of ER3 to `0x0080`, multiplies the low half by `0x0080`, sign-extends the result, shifts left once, and adds `0x3E048`. PC `0x69CA` stores the computed page-base address in RAM `0x61165C`. In other words:

```
map_page_base = 0x3E048 + selector * 0x100
```

The computed pointer at `0x61165C` is read again at PCs `0x6A66`, `0x6B32` and `0x6DCA`, confirming it is used as a dynamic lookup-map base.

Selector table B is noteworthy: its common value is 20 (126 of 128 entries), and map page 20 at `0x3F448` is completely empty. This is consistent with a default/no-record path, but the table's complete branch semantics are not yet proven. The observed selector tables produce page IDs 10–21; they do not explain all pages 0–9 and 22. The intermediate class table has values 0–9, but its semantic owner and relationship to the two selector tables are still unresolved.

The new C++ `Swp00MapPageSelectorTables` reads all three tables, validates the H8 instruction signatures and exposes the selector values without assigning Program/Voice/Element names. It also provides the verified `map_page_base(selector)` address calculation for selectors 0–22. It does not choose which table/branch applies to a particular voice.

Reproduce the ROM audit with `python3 tools/qs300_h8_map_page_selector_audit.py /path/to/qs300.zip`.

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
