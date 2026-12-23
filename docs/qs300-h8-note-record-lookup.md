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

The code at `0x09F52` uses page 0. A separate selector path now explains dynamic pages 0–21 and derives its index from `[ER6+3]`; however, the Program/Voice/Element-level meaning of that field is still unresolved. The implementation therefore keeps the source byte opaque rather than labelling it as a program or element number.

## H8 map-page selector and page-base calculation

The H8 selector is now traced from its caller through the three lookup tables and into the dynamic map-page base. The selector routine begins at `0x06916`; its relevant code window `0x0691E..0x069CF` has SHA-1 `4ca7205ad63983ff2dc5353562198d9780a24fdb`.

### Input provenance

The verified path is:

| PC | Operation | Meaning established by the code |
|---:|---|---|
| `0x06E2A` | `MOV.B R0L,R2L` | Preserve the routine's incoming low-byte parameter |
| `0x06E2C` | `MOV.L @0x00611558,ER6` | Load the structure pointer from SubCPU RAM |
| `0x06F88` | `MOV.B R2L,R0H` | Put the incoming parameter in the high byte of the selector pair |
| `0x06F8A` | `MOV.B @(0x0003,ER6),R0L` | Read the table index from structure field `ER6+3` |
| `0x06F8E` | `BSR.W 0x06916` | Call the page-selector routine |
| `0x0691A` | `MOV.W R0,R5` | Preserve the input pair in R5 |

The selector table index is **R5L**, copied from `R0L`, which came from byte `[ER6+3]`. The high byte **R5H** is used separately to locate a state record at:

```
state_record = 0x60C5AE + R5H * 0x120
```

The routine reads the global mode byte at RAM `0x60FDC0` and, for alternate mode, tests state-record bytes at offsets `+1` and `+2`. The exact machine-level fields and address arithmetic are verified. Their higher-level identity as Program, Voice, Element, channel, or another QS300 object is **not** assigned yet.

### Exact table-selection branches

The three 128-byte tables are direct sources of page numbers:

| Table | ROM offset | Page values | Firmware branch |
|---|---:|---:|---|
| Primary page selector (historically called class dispatch) | `0x39A02` | 0–9 | Used when global mode is not 1 |
| Selector table A | `0x39A82` | 10–17 and 21 | Global mode 1 and state-record byte `+1 == 0x7F` |
| Selector table B | `0x39B02` | 18–20 | Global mode 1, byte `+1 != 0x7F`, and byte `+2 == 0` |
| Selector B default byte | `0x39B81` | 20 | Global mode 1 and byte `+1 != 0x7F`, byte `+2 != 0` |

The primary table's values 0–9 are not an intermediate class code: the H8 code stores its selected byte directly to RAM `0x61165A`, exactly like the outputs of tables A and B. The global-mode comparisons at `0x69A4` route mode 0, mode 2, and all other non-1 values through the primary table. Only mode 1 uses the alternate A/B/default branch.

Sparse table entries:
- Primary table `0x39A02`: indices 8→1, 16→2, 24→3, 25→4, 32→5, 40→6, 48→7, 56→9, 127→8; all other entries are 0.
- Selector A `0x39A82`: index 1→21, 8→11, 16→12, 24→13, 25→14, 32→15, 40→16, 48→17; all other entries are 10.
- Selector B `0x39B02`: index 0→18, index 1→19; all other entries are 20. The fixed default at `0x39B81` equals `tableB[127]`, also page 20.

### Dynamic page-base calculation

At PC `0x69B2`, the routine loads the selected page number from RAM `0x61165A`. The verified sequence at `0x69B8..0x69C7`:

1. loads `0x0080` into E3;
2. multiplies the selector by `0x0080`;
3. sign-extends the result and shifts it left once;
4. adds `0x3E048`;
5. stores the full page-base pointer at RAM `0x61165C` (store instruction at `0x69C8`).

Therefore:

```
map_page_base = 0x3E048 + selector * 0x100
```

The pointer at `0x61165C` is subsequently read at PCs `0x6A66`, `0x6B32` and `0x6DCA`. Across the three selector tables, pages 0–21 are produced; page 22 is not produced by these tables and still needs its own path traced. Page 20 at `0x3F448` is empty, matching the firmware's explicit fallback value 20.

The C++ `Swp00MapPageSelectorTables::resolve()` now implements these exact global-mode and state-flag branches and returns both the selected page number and its base address. It does not attach Program/Voice/Element labels to the input field.

Reproduction: `python3 tools/qs300_h8_map_page_selector_audit.py /path/to/qs300.zip`. The ROM audit verifies the ROM fingerprint, table hashes, H8 caller and branch instruction bytes, relative BSR target, all output ranges and the page-base calculation.

## H8 MIDI channel → part-state slot routing

The H8 routine at normalized SubCPU ROM `0x24A0..0x24F7` (88 bytes, SHA-1 `3bb616ddd627596a3812ab58dfd12f151f93953f`) maps the low nibble of a MIDI status byte into one of 32 internal part-state slots.

### Input provenance

The queue reader at `0x23F6..` advances the ring-buffer read index in RAM `0x61112C` and reads bytes from queue base `0x611132`:

| PC | Destination | Role |
|---:|---|---|
| `0x241A` | R0L | MIDI status byte |
| `0x2448` | R0H | first MIDI data byte |
| `0x2482` | R1L | optional second MIDI data byte |
| `0x249E` | R4L | separate routing tag after the MIDI bytes |

At `0x24AC`, the firmware executes `MOV.B R0L,R6H` and `AND.B #0x0F,R6H`. Thus the input index is the MIDI status low nibble: **the MIDI channel nibble**, not R0H and not the data byte.

### Routing-tag transform

The additional byte read into R4L at `0x249E` is separate from the MIDI status/data. It controls the exact slot transform:

| Routing tag | Index used for table lookup |
|---|---|
| `0x02` or `0x04` | `(MIDI status & 0x0F) + 0x10` |
| `0x03` | `0x1F` |
| any other value | `MIDI status & 0x0F` |

Paired MainCPU/SubCPU evidence confirms that the byte stored at RAM 0x611F03 is a packet trailer consumed after the standard MIDI event, not a MIDI status or data byte. Its Yamaha-level part/mode label remains unknown; see docs/qs300-h8-midi-packet-routing.md.

### Forward and reverse slot permutations

The forward 32-byte table at `0x38C88` has SHA-256 `a7e4912f7d5fb20b8857cccb42147e799bee57f7e8d6c93ede1353ee5020a06f`. It maps channel/normalized indexes 0–9 to slots 1–9,0; indexes 10–31 map to themselves.

The reverse table at `0x38CA8` has SHA-256 `fd8e96569d47025e918c353ab61de35559a47fd5f15626a127c5150fef3c1e79` and is the exact inverse. The reverse routine at `0x10260..0x1027D` reads it at `0x10270` and writes the recovered index at state-record byte `+0x10D).

The forward routine writes the selected slot to RAM `0x611561), calculates `0x60C5AE + slot × 0x120`, and stores that pointer in RAM `0x611558). It also stores the transformed pre-permutation index at state-record offset `+0x10D`.

The C++ `Swp00PartStateSlotMap` now implements both directions. CTest covers MIDI status nibble extraction, all routing-tag branches, the two tables and malformed-table rejection. The ROM audit validates the H8 instructions, queue byte provenance and all forward/reverse table references.

**Interpretation boundary:** the MIDI channel nibble and the additional byte's packet-trailer role are now identified. The Yamaha-level meaning of trailer values and the way this part state feeds factory Voice/Element selection remain unresolved.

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

The command prints the resolved pool index/address and raw 30-byte record. The H8-derived map-page branch is implemented; the semantic meaning of the source byte `[ER6+3]` remains opaque.

## Still open

1. Trace the code that chooses the map page for a factory Voice/Element and the source/meaning of the byte at `ER6+0x6F`.
2. Decode the 30-byte record prefix and the fields consumed by the note-record copy routine.
3. Trace non-zero Element Address Offset, root pitch and the H8 pitch conversion from the factory Element through the sample record to RAM shadow `0x611FC0`.
4. Establish normal playback reachability and render a factory Voice such as CrystaLake using the resulting record and descriptor chain.

This lookup closes a concrete firmware layer, not the entire Voice/Element/velocity dispatch or the final audible factory sound.
