# QS300 sample-record fields copied into the AWM2 RAM shadow

Date: 2026-12-22

## Verified descriptor pointer path

The SubCPU firmware uses RAM address **0x6115CA** as a 32-bit pointer. The following normalized H8 instructions are present in the audited SubCPU ROM:

- At **0x064E4**, MOV.L #0x0003B6EA,ER0 loads a static ROM address; at **0x064EA**, the firmware stores ER0 to RAM **0x6115CA**.
- At **0x09F72**, the firmware has a second writer that stores ER3 to **0x6115CA**. This is a dynamic pointer write; the full computation of ER3 is not yet reconstructed.
- At **0x0B21E**, the code loads the 32-bit pointer from **0x6115CA** into ER0.
- At **0x0B1CE**, a verified BSR rel8 has the exact target **0x0B21E**.

The code window **0x0B21E–0x0B26B** is 78 bytes and has SHA-1:

97af31784f1df5d64ff3399216c0a272494b9e26

## Exact record-offset to RAM-shadow transfers

The block reads bytes/words relative to the pointer in ER0 and writes them to the SubCPU AWM2 RAM shadow:

| Record offset | Read operation | RAM-shadow destination | Existing destination meaning |
|---:|---|---:|---|
| 0x13 | byte | 0x611FA8 | sample start / pre-loop position, high byte |
| 0x14 | byte | 0x611FA9 | sample start / pre-loop position, low byte |
| 0x16 | word high/low | 0x611FC2–0x611FC3 | loop count |
| 0x18 | word high/low | 0x611FBC–0x611FBD | sample address high/middle |
| 0x1A | word high/low | 0x611FBE and 0x611FBB | sample address low and format/control |

These destinations are independently connected to SWP00 channel registers by the existing AWM2 parameter-writer audit: pre-loop position, loop count, sample address and format/control. Together, the audits close a real link from a pointer-based firmware record into the same RAM shadow that the firmware later copies to the SWP00 channel window.

One static example pointer is initialized to 0x0003B6EA. The audit reports the raw ROM bytes at record offsets 0x13/0x14, 0x16/0x17, 0x18/0x19 and 0x1A/0x1B; it does not infer the complete record schema from that one example.

## What this proves—and what it does not

Verified:
- the SubCPU ROM fingerprint;
- the 78-byte code-window hash;
- the 0x0B1CE call edge into the block;
- the descriptor-pointer load from 0x6115CA;
- one static and one dynamic writer to that pointer;
- all eight source-read/destination-store instruction pairs.

Still unresolved:
- where the dynamic pointer in ER3 comes from and how it is selected;
- whether the record pointer is selected by program, part, element, key or velocity;
- the full reachability of this path during normal voice playback;
- the full record format and how the rest of the AWM2 shadow fields are populated.

This is therefore a verified **sample-record-to-shadow data path**, not yet a factory QS300 Voice/Element/Key/Velocity translator. The project must not label the current community/reference zone bank as factory presets until the upstream selection logic is recovered.

## Reproduce

python3 tools/qs300_h8_sample_descriptor_shadow_audit.py /path/to/qs300.zip

The tool is read-only; it does not write, export or include ROM bytes in the repository.


## Note-index to sample-record pool lookup (2026-12-23)

A further H8 layer has now been identified upstream of this copy routine. At SubCPU PC `0x09F52–0x09F72`, the firmware:
1. loads lookup-map base `0x3E048` and 30-byte record-pool base `0x3B6EA`;
2. reads an 8-bit index from `ER6+0x6F` and doubles it;
3. fetches a big-endian 16-bit byte offset from a selected 128-entry map page;
4. adds the offset to `0x3B6EA` and stores the pointer at RAM `0x6115CA`.

The map region holds 23 pages. Across them, 1,359 entries are non-empty; every non-empty offset is 30-byte aligned, and all 353 records are referenced. The actual page-selector computation is not decoded yet, so page IDs are not labelled as Programs or Elements. See [docs/qs300-h8-note-record-lookup.md](qs300-h8-note-record-lookup.md).

The 30-byte record pool feeds the already-verified copy block at `0x0B21E`. That block reads offsets `+0x13/+0x14/+0x16/+0x18/+0x1A` and transfers the results to the AWM2 RAM shadow. This makes the note-index-to-record-pointer edge concrete; it still does not identify the full upstream factory Voice/Element/velocity selection.
