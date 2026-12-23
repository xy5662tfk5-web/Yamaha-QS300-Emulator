# Project status

Date: 2026-12-22

## Repository and latest verified build

- Public repository: https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator
- Default branch: `main`.
- Last functional audio/UI commit: `6ef5adf9f6b7cd6496f651b7c16e601d8d0f170a` — RuntimeBundle bank/program selection and MIDI keyboard feedback. Subsequent commits added read-only firmware audits and documentation.
- Core CI run [51057094717](https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator/actions/runs/51057094717): Ubuntu and Intel macOS jobs passed.
- JUCE build run [51057094493](https://github.com/xy5662tfk5-web/Yamaha-QS300-Emulator/actions/runs/51057094493): Intel x86_64 AU, VST3 and Standalone build and artifact verification passed.
- Latest build artifact: `QS300-Intel-macOS-AU-VST3-Standalone`, 15,449,749 bytes, SHA-256 `8facb94a8d6b19cb78083c4eb6eb6cbe5c348ad52e94a06802ebc1fcc8271474`, artifact ID `17545514347`. CI verified that it contains the AU component, VST3 bundle, Standalone app and `qs300_render_probe`.
- ROM dumps and private RuntimeBundle files remain outside Git.

## Implemented in the current tree

- C++17/CMake host-independent audio core and CI on Ubuntu plus Intel macOS.
- RuntimeBundle structure, Wave ROM CRC, sample records and community/reference voice-zone parser.
- `FactoryVoiceBank` C++ parser for all 128 firmware-resident Normal Voice records, preserving raw 61-byte Common and 80-byte Element blocks and exposing the complete Yamaha-documented Element byte map: LFO, PEG, FEG, filter/level key scaling, AEG, 14-bit Address Offset and signed Resonance Sensitivity. A separate CTest regression checks the exact table boundary, record terminators, CrystaLake Wave Numbers, key/velocity limits, transposition and detune.
- SWP00 sample streaming/decoding for PCM16, packed PCM12, PCM8 and compressed8 DPCM, with phase accumulation, pitch step, interpolation, looping and bounds checks.
- Per-channel AWM2 envelope, low-pass filter, LFO, mixer and dry/reverb/chorus/variation send routing.
- 32-slot dry AWM2 MIDI renderer, including up to four matching element zones per note, note-on/off, sustain, all-notes-off, all-sound-off and provisional voice stealing.
- MAME-derived SWP00 MEG processor with four Variation branches, Chorus, Reverb, fixed-point LFO/interpolation and the reference delay-buffer layout. It is connected after the AWM2 mix.
- MEG register-file mirror: 64 offset words, 192 constant words and the control byte.
- JUCE editor with the embedded 3D SVG panel, MIDI input, bank/program selection, six front-panel controls, and separate RuntimeBundle/ROM-folder loaders.
- Intel macOS AU, VST3 and Standalone targets; the latest CI verifies all three x86_64 bundles for macOS 12+.
- ROM audit, voice/sample probes, offline WAV render probe, MEG profile/record extractors, H8 dispatch/sample-test/mailbox/AWM2 parameter-writer audits and core regression tests.

## Verified ROM and RuntimeBundle inputs

The supplied `qs300.zip` was independently re-audited on 2026-12-22. All five sound/control ROM chips and the LCD CGROM match the MAME QS300 file sizes, CRC32 and SHA-1 fingerprints:

| Device | File | Size |
|---|---|---:|
| Main CPU | `xq055e0.ic04` | 1 MiB |
| Main CPU | `xq320e0.ic24` | 1 MiB |
| SubCPU | `xq056e0.ic09` | 512 KiB |
| SWP00 Wave | `xq057c0.ic10` | 2 MiB |
| SWP00 Wave | `xq058c0.ic11` | 2 MiB |
| LCD CGROM | `t6963c_0101.bin` | 1 KiB |

After the per-chip H8 word swap, the assembled Main CPU region is 2 MiB, CRC32 `938E8F14`, SHA-1 `094f1a606ac2394a81e07b6cbbc187a997ee1081`; the SubCPU is 512 KiB, CRC32 `9E719C4F`; and the 4-MiB Wave ROM is CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.

The supplied private RuntimeBundle has:
- `wave1.bin`: 4 MiB, CRC32 `4261C0BC`, matching the audited QS300 Wave ROM.
- `samples.psv`: 1,481 records — 619 PCM12, 571 compressed8 and 291 PCM8.
- `voices.psv`: 12,167 key/velocity zones, 2,213 active elements and 1,088 selectors.
- `runtime.ini` declares `CS1X_RUNTIME_BUNDLE_V3`; this is a private bundle-format label, not a CS1x firmware image. Selector MSB 127 and zero-based LSB values are a private experimental namespace, not Yamaha factory MIDI bank numbers.

A direct local data audit found no invalid sample spans/format labels, no unknown voice-to-sample references and no out-of-range voice-zone/register values. All 1,481 sample records are referenced. The maximum number of simultaneously matching zones for an exact selector/key/velocity is four, within the current renderer's element limit.

This validates ROM identity and the supplied bundle's internal catalog consistency. The private voice catalog is community/reference-derived, not an authenticated factory QS300 preset dump.

## Factory Normal Voice ROM recovery (2026-12-22)

- The factory voice table is now located in the normalized SubCPU ROM `xq056e0.ic09` at `0x64094`; the Main CPU name/category table is in normalized `xq320e0.ic24` at `0x2CF82`.
- The 128 compact records parse sequentially. Each record contains a 61-byte Common block, one 80-byte block per enabled Element (switch-mask bits 0–3), and a zero terminator. All 128 terminators are zero; every SubCPU category matches the Main CPU entry; 126 names match byte-for-byte. The two ROM spelling differences are `AutumnWind/AutumnWnd` (slot 22) and `Dimension/Dimenzion` (slot 107).
- Element-count distribution: 2 voices with one Element, 23 with two, 40 with three and 63 with four. The compact ROM record is not the fixed 381-byte MIDI bulk-dump format; disabled Element blocks are omitted internally.
- Factory preset 1, CrystaLake, is a 302-byte record at `0x64094`: Elements 1–3 enabled, Wave Numbers 215/227/227, all keys 0–127 and velocities 1–127. The Yamaha Wave List names these `Ow Digi 21` and `Lw Pad 2`; its Variation Type `06 00` is Delay L,R. The detailed parameter field map and raw Element bytes are in [docs/qs300-factory-voice-rom-layout.md](docs/qs300-factory-voice-rom-layout.md).
- Reproduce with `python3 tools/qs300_factory_voice_rom_audit.py /path/to/qs300.zip`. The parser and layout report are read-only; raw ROMs remain outside Git.
- This closes factory Voice record extraction, not factory playback. Factory Wave Number-to-descriptor/key-zone selection is now resolved in a separate C++ Wave directory and crosswalk audit. The audible renderer still uses the independent community/reference zone catalog; Address Offset, root pitch, firmware conversion into the RAM shadow/SWP00 and audible comparison remain open.

### Complete factory Element parameter decoding (2026-12-23)

- Expanded the C++ Element model from a handful of core fields to the full Yamaha Table 2-4 byte map (0x00..0x4F): LFO, PEG, filter scaling/FEG, level scaling, velocity curve, pan, AEG, Address Offset and Resonance Sensitivity.
- Signed bipolar fields are exposed relative to 0x40; multi-stage rates, levels, key-scaling breakpoints and offsets are retained as typed arrays. The original 80-byte block is still preserved byte-for-byte.
- The ROM audit now emits the corresponding typed fields for every active factory Element. Deterministic tests cover arrays, signed fields, AEG decay levels and 14-bit Address Offset boundaries.
- The companion range-audit tool checks all typed fields against Yamaha's per-parameter limits. The supplied ROM's 420 active Elements pass with zero violations.
- This is complete factory parameter extraction only. No speculative conversion into SWP00 registers or DSP audio parameters has been added.

### Yamaha Element parameter byte map cross-check (2026-12-23)

- Compared the 80-byte Element offsets in the factory ROM parser with Yamaha's official QS300 MIDI Implementation table (Normal Voice Element, Table 2-4, printed pp. 51–52).
- Confirmed the 14-bit Address Offset is bytes 0x4D–0x4E, with first byte bits 13..7 and second bits 6..0; byte 0x4F is a separate signed Resonance Sensitivity parameter (-7..+7, centered at 0x40).
- The factory Element parser now exposes Resonance Sensitivity as a signed value and the ROM audit tool emits it. Tests cover a middle offset (0x0934), maximum offset (0x3FFF), low-byte-only offset (0x007F), and sensitivity endpoints.
- Re-auditing 420 factory Elements: 52 have non-zero Address Offset; 368 are zero. Offsets span 0x004E..0x3FFF with 33 distinct non-zero values. Resonance Sensitivity spans -5..+7 in the supplied factory preset set.
- This confirms data decoding and byte locations only. It does not claim Address Offset or Resonance Sensitivity has yet been converted to correct runtime SWP00 values.

## H8 note-index → 30-byte sample-record lookup (2026-12-23)

- The SubCPU ROM contains a 353 × 30-byte record pool at `0x3B6EA`, ending exactly at `0x3E048`.
- The lookup region `0x3E048..0x3F747` is 23 pages × 128 big-endian 16-bit byte offsets. `0xFFFF` is an empty slot; every other offset is aligned to 30 bytes and lies in the record pool.
- All 23 pages contain 1,359 non-empty entries in total. Every one of the 353 record slots is referenced at least once; no pool record is unused.
- H8 code at `0x09F52..0x09F78` loads map base `0x3E048`, record base `0x3B6EA`, reads the 8-bit index from `ER6+0x6F`, multiplies by two, fetches a BE16 relative byte offset and stores the resolved pointer at SubCPU RAM `0x6115CA`.
- The separate verified routine at `0x0B21E` loads that pointer and copies record offsets `+0x13/+0x14/+0x16/+0x18/+0x1A` into the SWP00 parameter shadow. This connects a runtime-selected sample record to the previously verified parameter writer.
- Added `Swp00NoteRecordMap`, CTest, and `qs300_note_record_probe`. The C++ reader validates fixed boundaries, 30-byte alignment, bounds, all 353 record references and retains each record raw.
- The H8 map-page selector is now traced through its caller and branch conditions. The routine at `0x06916` is called from `0x06F8E`: `R0H` is sourced from `R2L`, while `R0L` is read from byte `[ER6+3]` (ER6 was loaded from RAM pointer `0x611558` at `0x06E2C`). The selector uses `R5L` as the table index and `R5H` to address a state record at `0x60C5AE + R5H*0x120`. For global mode 1 at `0x60FDC0`, state-record byte +1 equal to `0x7F` selects table A `0x39A82`; otherwise byte +2 equal to zero selects table B `0x39B02`; otherwise the fixed default `0x39B81` yields page 20. All other global modes use the primary page-selector table `0x39A02`, whose 0–9 outputs are direct page numbers, not intermediate class codes. The selected page is stored at `0x61165A`; the verified calculation `0x3E048 + selector×0x100` stores the dynamic page base at `0x61165C`. The tables produce pages 0–21; page 22 remains unaccounted for. The byte `[0x611558]+3` is now established as the machine-level table index, but its Program/Voice/Element meaning and the input parameter's meaning remain open.
- The H8 part-state setup is now traced from the MIDI queue. The status byte is read into R0L at PC `0x241A`, its low nibble is copied to R6H at `0x24AC), and therefore represents the MIDI channel nibble. A separate routing tag is consumed from the ring queue at `0x249E): tags `0x02/0x04` add `0x10` to the channel nibble, tag `0x03` forces index `0x1F`, and other tags retain the channel nibble. The forward permutation at `0x38C88` selects the internal slot; firmware writes the slot to `0x611561` and computes `0x60C5AE + slot*0x120` into pointer `0x611558`. The inverse table `0x38CA8` is used at PC `0x10270` to recover the channel/index field at state-record offset `+0x10D`. Added bidirectional C++ `Swp00PartStateSlotMap`, CTest and queue-aware ROM audit. The packet-framing role of the extra byte is now verified as a per-packet routing trailer; the Yamaha-level meaning of each tag value and the factory Voice/Element relationship remain open. See [docs/qs300-h8-midi-packet-routing.md](docs/qs300-h8-midi-packet-routing.md).
- Added C++ `Swp00MapPageSelectorTables::resolve()`, CTest coverage for the primary/A/B/default branches, and ROM audit checks for caller input provenance, BSR target, mode branches and page-base store. Core CI syntax-checks the H8 audit script.
- The byte at `ER6+0x6F` is used as the 0–127 map-entry index by the separate note-record lookup at `0x09F52`; its upstream source/meaning is not yet known. The record prefix (0–18) and byte 29 remain opaque; only the later sample-metadata copy fields are verified.
- Added `tools/qs300_h8_note_record_lookup_audit.py` and `tools/qs300_h8_map_page_selector_audit.py`; both are read-only ROM-fingerprint/code/table audits, syntax-checked in Core CI.
- Detail: [docs/qs300-h8-note-record-lookup.md](docs/qs300-h8-note-record-lookup.md).

## H8 MIDI packet framing and part-state routing trailer (2026-12-23)

- Paired MainCPU/SubCPU ROM analysis confirms the additional byte read at SubCPU PC 0x249E is a packet trailer after the standard MIDI event, not a MIDI data byte.
- Four normalized MainCPU code windows at 0x3BB8, 0x3BE6, 0x3C14 and 0x3C42 prepare Control Change / Program Change messages and call the byte sender at 0x00F61C. They demonstrate both four-byte packets (three MIDI bytes plus trailer) and a three-byte Program Change packet (two MIDI bytes plus trailer). The full runtime reachability of the enclosing caller is not asserted.
- SubCPU PC 0x2450 uses the status-class lookup at 0x2F844 (03 03 03 03 02 02 03 00) to consume the standard MIDI message length; after the optional data2 read at 0x2482, it reads the trailer at 0x249E and stores it in 0x611F03 at 0x24A6.
- For demonstrated status bytes B8 and C8, trailer 0x02 converts channel nibble 8 to normalized index 24; the forward permutation selects internal slot 24 and state record 0x60E0AE.
- The existing Swp00PartStateSlotMap already implements this transform. Added tools/qs300_h8_midi_packet_routing_audit.py, with checks for three CPU ROM fingerprints / assembled MainCPU identity, four MainCPU producer windows, seven SubCPU parser sites, message-length table, and route result. Added documentation and a checked report.
- Boundary: trailer values 0x03 and 0x04 are proven in the SubCPU transform but not yet matched to MainCPU producer examples. The full Yamaha-level semantics of 0x611F03, caller reachability, and factory Voice/Element selection remain unresolved.

## Factory Wave Number → AWM2 descriptor resolver (2026-12-23)

- Added C++ `Swp00WaveDirectory` reading the normalized SubCPU ROM pointer table at `0x43E98` (247 big-endian pointer entries) and the 1,141 16-byte descriptor records beginning at `0x3F748`.
- All 246 Wave Number groups are non-empty, pointer-aligned and monotonic. Every group has exactly one final `0xFF` terminal key marker and a continuous MIDI 0–127 key map without gaps or overlaps.
- Descriptor fields independently parsed: samples-before-loop (BE16), loop sample count (BE24), loop anchor (BE24), format/control byte and MIDI key low/high. Bytes 0–3 and byte 13 remain raw/opaque.
- The SWP00 start/data-address formula calculated from loop anchor, pre-loop count and format/control matches all 1,141 entries in the independent `qs300-samples.psv` catalog (1,141/1,141), including PCM16/PCM12/PCM8/compressed8 mode rules.
- Full factory Voice expansion: 128 Preset Voices, 420 enabled Elements, 118 distinct Wave Numbers used, 2,222 factory Element × descriptor intersections, zero missing groups and zero key-coverage gaps.
- 52 of 420 factory Elements have non-zero Address Offset values. They are preserved raw and not applied pending H8 firmware conversion evidence.
- CrystaLake is now resolved exactly: Element 1 / WN215 → descriptors 1002–1007 across key ranges 0–41, 42–53, 54–77, 78–95, 96–101 and 102–127; Elements 2–3 / WN227 → descriptors 1065–1068 across 0–80, 81–101, 102–108 and 109–127.
- Added `tools/qs300_factory_voice_awm2_crosswalk.py`, `docs/qs300-factory-voice-awm2-crosswalk.md`, C++ `Swp00WaveDirectory` and regression test, plus `qs300_factory_voice_probe` CLI accepting ROM directory, factory slot, MIDI note and velocity.
- This resolves WN/key-zone selection only. It does not yet establish factory root pitch, non-zero Address Offset application, pitch-word conversion, AEG/FEG/PEG register conversion, normal-playback caller reachability or an audible factory voice render.

## Q3V full-bank layout and partial C++ reader (2026-12-22)

- Four 32-KiB full-bank Q3V images have been extracted from the repository ZIP archives into a short-lived CI artifact for direct byte analysis.
- Verified 32-KiB section boundaries:
  - `0x0000..0x007F`: 128-byte header/reserved area, signature `YQ3VIC     V1.00`.
  - `0x0080..0x087F`: 128 per-slot 16-byte extension records (still opaque).
  - `0x0880..0x26FF`: 128 × 61-byte Common records. These are exact matches to the Common portion of Yamaha 381-byte SysEx Normal Voice dumps.
  - `0x2700..0x7E7F`: 280 × 80-byte candidate Element records. Raw blocks match the documented SysEx Element representation.
  - `0x7E80..0x7FFF`: 128 per-slot 3-byte trailer records (still opaque).
- The section arithmetic is exact and contiguous: 0x80 + 128×16 + 128×61 + 280×80 + 128×3 = 0x8000.
- The Common Element Switch masks report 270 active Elements in EIGVOICE, 279 in Gospel and 269 in BB2000, within Yamaha's documented maximum of 280.
- The Q3V→Element-pool reference rule is **not yet decoded**. The 16-byte extension does not expose simple pool indices; the 3-byte trailer is not a direct list of the matched pool slots. Some 80-byte raw Element blocks occur at multiple pool positions, so first-match byte search cannot establish the original pointer.
- Added C++ `Q3VBankImage` structural reader and CTest. It validates the full-bank signature/size, parses 128 Common records, decodes the 280 pool blocks' basic Wave Number/key/velocity fields, and preserves both opaque per-slot sections unchanged. It intentionally does not attach pool Elements to Voices yet.
- Detail: [docs/qs300-q3v-bank-layout.md](docs/qs300-q3v-bank-layout.md).

## Native User Voice and SysEx corpus (2026-12-22)

- A read-only inventory of all 18 repository ZIP archives found 19 native QS300/QS-family data files: 11 Q3A, 4 Q3V, 1 Q3S and 3 QVB.
- Yamaha documents Q3V as All User Voice data (128 User Voice slots, maximum 280 Elements); Q3A as All Data (Songs, Phrases, User Patterns, User Voices and chains); and Q3S as a Song file carrying Voice, output-select, play-effect and Pattern/Chord/Tempo track data. QVB has not been established as a native Yamaha disk format; retain it as a third-party bank candidate.
- File signatures recovered from the archives: `YQ3VIC     V1.00`, `YQ3ALL     V1.00`, and `YQ3SNG     V1.00`. The Q3V files are mostly 32 KiB; one variant is 32,908 bytes. Do not assume the disk representation is 128 concatenated 381-byte SysEx dumps.
- The repository SysEx corpus contains 1,472 Normal Voice bulk-dump messages. SHA-256 deduplication across the complete corpus yields 736 distinct 381-byte payloads. A further 128 request messages in `qs_others.zip:qs300req.mid` address all 128 User Voice slots at 0x0000, 0x0080, ... 0x3F80 (stride 0x80).
- The uploaded `qs_others.zip`, `qs_xstasy_1-4.zip` and `qs_vintage2VC_6-8.zip` README files identify these as User Voice patch banks loaded by playing the MIDI file, selecting Bank 64 (Cakewalk 8064), then Patch 1. They are decoder test data, not the factory preset ROM.
- `qs_factory_1-4.zip` contains only 64 Voice messages (the present MIDI members are Bank 1 and Bank 4); the archive name is not evidence of a complete factory-preset dump.
- Reproducible inventories: `tools/qs300_sysex_bank_audit.py`, `reports/qs300_sysex_bank_inventory.json`, `tools/qs300_native_disk_file_audit.py`, and `reports/qs300_native_disk_file_inventory.json`. The detail report is [docs/qs300-native-disk-file-findings.md](docs/qs300-native-disk-file-findings.md).

## Firmware and MEG evidence

- The Main CPU and SubCPU H8/3002 firmware ROM images are present in the supplied archive; their reset vectors resolve to Main CPU `0x001876` and SubCPU `0x000116` after MAME word-swap normalization.
- The SubCPU reset path reaches a 32-slot SWP00 channel initialization routine.
- A read-only ROM audit verifies two adjacent 128-entry, 32-bit dispatch banks at `0x2F444` and `0x2F644`. Bank 0 has 84 distinct destinations and 42 occurrences of fallback candidate `0x306E`; Bank 1 has 34 distinct destinations and 93 fallbacks. Thirteen direct absolute `MOV.B` reads of SubCPU RAM `0x611F03` are now inventoried. Three paths compare it with `1` and choose Bank 0/Bank 1; additional consumers compare values `2` and `3` or feed the byte into further logic. This is a shared mode/state byte, not only a two-bank switch. A ROM-wide direct absolute `MOV.B` write scan finds one writer at PC `0x024A6`, which stores `R4L` to `0x611F03`; indexed or register-indirect writers are not excluded. The flag writer consumes a byte from a 1-KiB queue at RAM `0x611132`, using the 10-bit read index at `0x61112C`; bits 4–6 of the byte select one of eight values in ROM lookup table `0x2F844` (`03 03 03 03 02 02 03 00`). This path therefore writes only values 0, 2 or 3, not 1; another/indirect writer or alternate path would be needed to select Bank 1. The same buffer has a 10-bit write index at `0x611130`: firmware at `0x016FC` writes bytes to `[ER1 + 0x611132]`, while firmware at `0x0EF42` consumes bytes from `[ER6 + 0x611132]`. This establishes a 1-KiB circular byte queue with separate 10-bit read/write indices. The producer path is now traced to the SubCPU vector-table entry `0x40` → handler `0x14F0`, which reads the inter-CPU mailbox latch at `0x400000` and calls the queue-put helper at `0x16F4` from two BSR sites (`0x1536` and `0x1542`). The MAME driver maps MainCPU `0x420000` writes to `slatch_w`, which asserts SubCPU input line 4; the SubCPU `0x400000` read acknowledges that interrupt. The MainCPU sender loops at `0x00F61C` and `0x00FA46` now have byte-verified signatures: both poll `0xFFFFD3` bit 6 before sending a buffered byte to `0x420000`. Three aligned ROM patterns at `0x003BE2`, `0x003C0E`, and `0x003C3C` resemble a four-byte buffer/count setup and call to sender `0x00F61C`, but incoming control-flow reachability is not established. Treat them as packet-call candidates, not confirmed executed senders. The two sender windows themselves show a buffered, handshake-based transport pattern; the payload semantics and enqueue branch conditions remain unknown. Reproduction: `python3 tools/qs300_h8_mailbox_audit.py /path/to/qs300.zip`. The routine also reads `0x611666` at PC `0x023FE`, whose role remains unclear. Separately, the handler index arrives in `R0H`, is copied to `R6L`, extended and shifted twice to form `index × 4`. Six firmware sites load full `MOV.L` pointers; four then perform indirect `JSR @ER4`. Bank 0 slots 118/119 point to the left/right pan sample-test wrappers; Bank 1 slots 118/119 use fallback `0x306E`. See `tools/qs300_h8_dispatch_table_audit.py` and `docs/qs300-firmware-analysis.md`.
- The channel-0 diagnostic path at `0x015556` is now byte-verified: it copies start=0, loop=441, format=0x40 (packed PCM12) and sample address `0x07ED0A` from ROM table `0x03F74C` into the SWP00 stream registers. The decoded loop has peak 32768, RMS 23170.537 and a dominant 1-kHz DFT component at 44.1 kHz with pitch `0x0800`. The old `0x0A4000`/PCM16 claim was a table-offset interpretation error, not a verified descriptor conflict. Reproduction: `python3 tools/qs300_h8_sample_test_audit.py /path/to/qs300.zip`.
- Static MEG profile/index tables, parameter lookup paths, two bounded ROM selector maps and 22 coefficient/offset record fingerprints are documented and match the supplied SubCPU ROM.
- A 346-byte SubCPU code block at `0x097B8–0x09911` is now verified as a RAM-shadow-to-SWP00 channel-parameter transfer candidate (SHA-1 `3d698a4dd6e3b261bb37658b90f98bddf6779863`). It derives a channel pointer by adding `0x00200000` to ER0 and performs 21 verified direct RAM-byte transfers for sample start, sample format/address, loop, pitch, decay, pan/level, LFO modulation and effect sends. Filter/control, one LFO byte and attack envelope fields use transformed writes. The block's entry reachability, channel-offset input, and upstream voice/key/velocity-to-RAM shadow mapping are not yet established. Reproduction: `python3 tools/qs300_h8_awm2_parameter_writer_audit.py /path/to/qs300.zip`.
- The pitch routine at `0x09B14` has a verified 116-byte code-window fingerprint. Both known callers (`0x0996A` and `0x0B388`) store its 16-bit result at RAM `0x611FC0`; the parameter-copy block then transfers `0x611FC0/FC1` to SWP00 pitch registers `0x0680/0x0681`. This closes the pitch result-to-hardware-register path, but caller-side units and full exponent/edge handling remain open. Reproduction: `python3 tools/qs300_h8_pitch_audit.py /path/to/qs300.zip`.
- A RAM-shadow audit inventories 146 direct absolute MOV.B/MOV.W accesses in `0x611FA8–0x611FC3` (81 stores, 65 loads). Two candidate regions, `0x0B220–0x0B26C` and `0x0B8E8–0x0B940`, copy data accessed via ER6 into sample-start/loop/format/address shadow fields. No direct BSR/JSR or aligned 32-bit pointer reference to either candidate start was found; indirect dispatch or a containing routine remains possible. Source structures and normal-playback reachability are not established. Reproduction: `python3 tools/qs300_h8_parameter_shadow_audit.py /path/to/qs300.zip`.
- The firmware audits recover static tables and source records, but not the live 16-bit MEG words calculated/copied from SubCPU RAM for each effect/part state.
- The H8 firmware is audited and partially traced, but complete H8/3002 execution and the general QS300 voice/element dispatch are not implemented.

## What is verified versus what is not

**Verified:** all six files in the supplied MAME QS300 ROM set pass the expected size/CRC32/SHA-1 checks; ROM assembly transforms and reset-vector extraction; RuntimeBundle sample/zone catalog integrity; the 1,201-entry firmware pitch curve, its two callers and 16-bit result stores into the SWP00 pitch shadow; synthetic pitch-curve loader/conversion tests; sample-format and block-level AWM2 tests; MEG register-window bounds/read-write tests; MEG DSP code paths execute under neutral test coefficients; CI compilation/tests; Intel AU/VST3/Standalone packaging. The user has reported audible output from the plug-in, while noting that the selected timbres are not yet accurate.

**Not yet verified:** factory Wave Number-to-descriptor/key/root-zone selection and factory Voice-to-SWP00 register mapping; exact firmware-derived pitch/envelope/filter register values in the audible renderer; a complete runtime MEG coefficient image and correct Reverb/Chorus/Variation output; comparison against a physical QS300. The factory Voice ROM records themselves are now structurally decoded and cross-checked. The new C++ parser and synthetic regression test are in the core build; they do not yet supply factory Wave Number-to-key-zone resolution or real-time factory SWP00 register values.

The MEG unit test selects all four Variation branches using dry-unity and zero-wet coefficients. This verifies that the branches are callable and deterministic under that test image; it does not validate the actual effect algorithms against a factory MEG configuration or hardware capture.

## Remaining work, in priority order

1. Decode the non-zero factory Element Address Offset field for the 52 affected Elements and trace its effect on the selected AWM2 descriptor/sample address.
2. Recover factory root pitch, element note scaling and the complete H8 pitch-word conversion/caller path from the Element/Part data into RAM shadow 0x611FC0.
3. Connect the exact factory Wave Number/key-zone resolver to the AWM2 runtime and replace provisional 16-byte element control profiles with H8-derived pitch, envelope, filter, LFO, level/pan and effect-send register writes.
4. Render CrystaLake dry at multiple notes and compare with a physical QS300 or trusted hardware recording before claiming factory playback fidelity.
5. Recover full MEG runtime coefficients and the 24-part sequencer/pattern model after factory dry playback is deterministic.
2. Trace factory Wave Numbers 215 and 227 through the AWM2 descriptor directory to the exact sample descriptors, note/root-key selection and descriptor address-offset handling; do not import community key-zone assignments as factory truth.
3. Trace the normal factory Note On/Program Change path from the selected 128-entry voice record through element selection, key/velocity rules, RAM-shadow population and the verified SWP00 parameter writer.
4. Port the recovered factory Voice/Element conversion into the existing renderer, replacing provisional 16-byte per-zone control profiles; validate one-note CrystaLake first, then all factory presets.
5. Finish the remaining H8 pitch routine branches and exponent/tuning boundary behavior; execute or faithfully reproduce Main/Sub H8/3002 control flow, RAM, mailboxes, interrupts and timers.
6. Recover a complete runtime MEG image (64 offset words, 192 constant words and control) from firmware data flow/live-state reconstruction; validate Reverb, Chorus and Variation against MAME and hardware.
7. Complete the 16-sequencer-part + 8-pattern-part model, controller/SysEx behavior and exact voice allocation.
8. Compare deterministic dry/wet renders with a physical QS300 before claiming hardware-equivalent fidelity.

Keep ROM dumps and private extracted tables outside the public repository.

## Factory Voice → per-note AWM2 playback-plan resolver (2026-12-23)

- Added `FactoryVoicePlaybackResolver` to connect the verified 128-entry factory Normal Voice bank with the 246-group / 1,141-entry SWP00 Wave Number directory.
- `resolve(voice_slot, midi_note, velocity)` returns up to four active factory Elements, preserving each complete raw 80-byte Element record and the exact key-split AWM2 descriptor selected for that note.
- `FactoryVoiceElementPlan::make_stream_config(pitch_word)` transfers loop anchor, pre-loop sample count, loop length, initial phase and format/control into the existing `Swp00StreamConfig`. Pitch must be supplied by the H8 pitch translator; no root pitch is guessed.
- The factory voice probe now uses the resolver and reports the plan-derived SWP00 stream fields.
- C++ regression coverage verifies a three-element CrystaLake note (WN215 + WN227 + WN227), key-zone lookup and stream configuration.
- Local validation against the supplied fingerprint-verified ROM scanned 48,867 factory Element/key combinations with no missing Wave Number descriptor; 118 distinct Wave Numbers are used across the 420 active factory Elements.
- **Remaining before audible factory playback:** determine root pitch and its H8 conversion, apply non-zero Address Offset, derive the 16 AWM2 channel-register values from factory Element parameters and trace the normal-playback call/part allocation. This resolver is a data-selection bridge, not a factory audio renderer.

## H8 MIDI pitch bend recovery and live renderer integration (2026-12-23)

- Disassembled and traced the SubCPU pitch-bend receive path: PC 0x021C8 stores the 14-bit wheel at part-state +0x78 and calls the updater at 0x09A6E.
- Confirmed the firmware uses part-state +0x23 (centered at 0x40), scales it by 0x0320, centers the wheel at 0x2000, normalizes the positive endpoint, and stores the signed high word of the 16×16 product at +0xC8.
- Added the exact integer routine as swp00_h8_pitch_bend_cents(), plus the conversion from MIDI RPN 0/0 whole semitones to the centered part-state sensitivity byte.
- Added live pitch setters to Swp00SampleStream and Swp00VoiceRuntime. ReferenceVoiceRenderer now remembers base pitch/cents per active slot and recalculates its pitch word on wheel or sensitivity changes without restarting the stream.
- JUCE MIDI routing now handles Pitch Wheel, RPN MSB/LSB selection and RPN 0/0 Data Entry MSB. It initializes sensitivity to two semitones (QS300 part parameter default 0x42) and keeps the current sensitivity when controllers are reset.
- C++ tests cover 0/2/24-semitone ranges, wheel endpoints, positive-endpoint normalization, and changing pitch while a sample stream is running.
- This closes the pitch-bend correction component only. Factory note root pitch, other per-note pitch scaling, PEG/key scaling and the remaining AWM2 register setup remain open. The new bend path currently applies to the reference RuntimeBundle renderer, not a complete factory voice renderer.
