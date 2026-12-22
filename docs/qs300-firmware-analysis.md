# QS300 firmware: first verified pass

Date: 2026-12-22

## ROM audit

The supplied `qs300.zip` contains the raw Main CPU pair, the SubCPU image, both SWP00 Wave ROM chips, and the LCD character ROM. The five sound/control ROM chips and the optional LCD ROM match the CRC32 and SHA-1 declarations in the MAME QS300 driver exactly.

| Device / file | Size | CRC32 | SHA-1 |
|---|---:|---|---|
| Main CPU `xq055e0.ic04` | 1 MiB | `ABDBCC1F` | `998c3cd5b14d407cb0e1fcdea9a9f585cf73fe5a` |
| Main CPU `xq320e0.ic24` | 1 MiB | `5FE1A151` | `7e06716795fdd24e33a922a1f3fe77e6082b2abb` |
| SubCPU `xq056e0.ic09` | 512 KiB | `FF0ED0F9` | `be80b5e7c701db708e435c2c825d562cf20a284e` |
| SWP00 Wave `xq057c0.ic10` | 2 MiB | `D4ADBC7E` | `32f653c7644d060f5a6d63a435ae3a7412386d92` |
| SWP00 Wave `xq058c0.ic11` | 2 MiB | `7B68F475` | `adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de` |
| LCD CGROM `t6963c_0101.bin` | 1 KiB | `547D118B` | `0dd3e3acd3d47e6ece644c98c390fc86587373e9` |

The H8 CPU images must be byte-swapped inside each 16-bit word, independently per chip, matching MAME's `ROM_LOAD16_WORD_SWAP`. The two Wave ROM files are concatenated sequentially without swapping. The assembled 2-MiB Main CPU region fingerprints as CRC32 `938E8F14`, SHA-1 `094f1a606ac2394a81e07b6cbbc187a997ee1081`. The assembled 4-MiB Wave ROM remains CRC32 `4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`.

Run the reproducible audit locally:

```sh
python3 tools/qs300_firmware_audit.py /path/to/qs300.zip
```

The utility reads an archive or extracted ROM directory, verifies checksums, applies the CPU word-swap in memory, and reports the H8 reset vectors. It does not write ROMs or copy them into the project.

## Reset vectors and CPU entry points

The MAME driver configures two Hitachi H8/3002 devices at 16 MHz. After applying the H8 word-swap:

| CPU | Reset-vector contents at ROM address 0 | Entry point | First instruction bytes |
|---|---|---:|---|
| Main CPU | `00 00 18 76` | `0x001876` | `04 C0 28 F2 E8 F7 38 F2` |
| SubCPU | `00 00 01 16` | `0x000116` | `7A 07 00 62 00 00 04 C0` |

The Main CPU entry starts with `orc #0xc0, ccr`, then manipulates the H8 internal register at `0xfffff2` and initializes several peripheral registers. The boot path later jumps into code near `0x001734`, where the stack is set to `0x00600172` and execution continues through the startup path at `0x001198`. At ROM offset `0x001790` there is an embedded literal string `HI8-3H V1.0 (c) Hitachi, Ltd. 1992.`; it is data, not an executed instruction sequence. This is firmware evidence, not yet a complete Main CPU disassembly.

The SubCPU entry starts by setting `sp = 0x00620000`, then masks interrupts and configures its internal peripheral registers. Its MAME address map places the 512-KiB ROM at `0x000000–0x07ffff`, SWP00 at `0x200000–0x2007ff`, the inter-CPU latch at `0x400000`, and 128 KiB of RAM at `0x600000–0x61ffff`.

The Main CPU map places its 2-MiB ROM at `0x000000–0x1fffff`, RAM at `0x200000–0x207fff`, the communication latch at `0x420000`, and the LCD controller at `0x440000–0x440001`.

## Reachable SubCPU SWP00 initialization

The SubCPU reset path at `0x000116` calls `0x00283e` from instruction `JSR` at `0x00022c`. This makes the following setup routine reachable from the reset entry, rather than merely a code fragment found elsewhere in the ROM.

The routine beginning at `0x00283e`:

1. Writes `0x01` to SWP00 base address `0x200000`.
2. Clears `0x20000c`, `0x20000d`, and `0x20000e`, and clears the Main/Sub shared RAM status word at `0x611fa4`.
3. Iterates across 32 channel slots. For slot index `n = 0..31`, it writes `0xfe` to `0x200500 + 2*n`, `0xff` to `0x200501 + 2*n`, and `0xff` to `0x2005c0 + 2*n`.
4. Returns at `0x0028a8`. The subsequent code at `0x0028aa` is a separate routine.

These are observed byte writes; the exact meaning of every register field still needs to be tied to SWP00 register semantics.

## Separate SubCPU setup block around 0x009518

A second region beginning at ROM offset `0x009518` contains a similar 32-slot initialization sequence. Its call path from reset has not yet been established, so it is kept separate from the reachable `0x00283e` initializer.

This second block:
- writes `0x01` to SWP00 base address `0x200000` and clears control bytes `0x20000c`–`0x20000e`;
- repeats the per-slot writes at `0x200500 + 2*n`, `0x200501 + 2*n`, and `0x2005c0 + 2*n`;
- writes additional constants at SWP00 offsets `0x37c/0x37d`, `0x202/0x203`, `0x22c/0x22d`, and `0x21a/0x21b`;
- reads 0x20000 bytes beginning at SubCPU ROM address `0x000116`, writes each bitwise-inverted byte to SubCPU RAM beginning at `0x600000`, then compares the copied data against the ROM source. This is a 128-KiB inverse-copy/verification sequence; its wider purpose still needs tracing;
- later fetches setup bytes from a table around SubCPU ROM address `0x03f74c`. For example, source bytes at `0x03f74c`, `0x03f74d`, `0x03f74f`, `0x03f750`, `0x03f754`, `0x03f751`, `0x03f752`, and `0x03f753` are written to SWP00 offsets `0x140`, `0x141`, `0x6c0`, `0x6c1`, `0x600`, `0x601`, `0x640`, and `0x641`, respectively.

This establishes that the firmware contains table-driven SWP00 setup. It does **not** yet prove the final Voice/Element/Key/Velocity-to-register mapping or identify a factory voice. Keep those interpretations provisional until the calling path and table structures are traced.

## SubCPU RAM-shadow to SWP00 channel-parameter writer candidate

A separate 346-byte H8 code block at `0x097B8–0x09911` is a much broader parameter-transfer example than the one-channel diagnostic tone path. Its normalized ROM window SHA-1 is `3d698a4dd6e3b261bb37658b90f98bddf6779863`.

At `0x097BE`, the code loads `0x00200000` into `ER1`, then executes `ADD.L ER1,ER0` (`7A 01 00 20 00 00 0A 90`). The following indexed byte stores use `ER0` as a SWP00 channel-relative base. The exact source-load and destination-store instruction pairs were independently checked against the SubCPU ROM by `tools/qs300_h8_awm2_parameter_writer_audit.py`.

The verified direct byte copies are:

| SubCPU RAM source | SWP00 channel offset | Parameter group |
|---:|---:|---|
| `0x611FAC` | `0x0440` | LPF/LFO control |
| `0x611FB5–0x611FB6` | `0x0540–0x0541` | Reverb / dry sends |
| `0x611FB7–0x611FB8` | `0x0580–0x0581` | Chorus / Variation sends |
| `0x611FB9–0x611FBA` | `0x05C0–0x05C1` | Level / pan |
| `0x611FB3–0x611FB4` | `0x0500–0x0501` | Decay envelope |
| `0x611FC0–0x611FC1` | `0x0680–0x0681` | Pitch word |
| `0x611FA8–0x611FA9` | `0x0140–0x0141` | Start / pre-loop position |
| `0x611FC2–0x611FC3` | `0x06C0–0x06C1` | Loop count |
| `0x611FBB–0x611FBC` | `0x0600–0x0601` | Format/control and sample-address high byte |
| `0x611FBD–0x611FBE` | `0x0640–0x0641` | Sample-address middle and low bytes |
| `0x611FAF–0x611FB0` | `0x0480–0x0481` | Additional LFO modulation |

Three other fields are transformed rather than copied byte-for-byte:

- `0x611FAA` is read by the setup code that derives SWP00 offsets `0x0400/0x0401`.
- `0x611FAD` and `0x611FAE` feed a conversion that writes `0x0441`.
- `0x611FB1` is used by a conditional conversion that writes the attack pair `0x04C0/0x04C1`.

This is strong firmware evidence that RAM fields around `0x611FA8–0x611FC3` form a runtime parameter shadow copied into a computed SWP00 channel window. It closes a major portion of the *parameter-to-register* side: pitch, sample start/format/address/loop, envelopes, filter/LFO controls and effect sends all have a firmware-derived transfer path. It is **not yet** proof that this RAM layout is a factory voice descriptor, how the channel offset in `ER0` is selected on entry, or how voice/key/velocity selection populates the shadow bytes. Static entry-point reachability remains unproven.

Reproduce the checks:

```sh
python3 tools/qs300_h8_awm2_parameter_writer_audit.py /path/to/qs300.zip
```

## Verified pitch lookup output into the SWP00 parameter shadow

The 1,201-entry pitch mantissa curve at `0x2D99A` is now connected to its downstream RAM-shadow field by verified caller instructions:

- At `0x0996A`, a `BSR rel16` calls the conversion routine at `0x09B14`; the following instruction at `0x0996E` (`6B A0 00 61 1F C0`) stores the 16-bit result register to SubCPU RAM `0x611FC0`.
- At `0x0B388`, a `JSR abs24` calls the same routine; at `0x0B38C`, the result is again stored to `0x611FC0`.
- The code window `0x09B14–0x09B88` has SHA-1 `deb7ce68510bf61433c1f915c0a43b7007cbcb95`.
- The separate RAM-shadow-to-SWP00 writer at `0x097B8` copies `0x611FC0/0x611FC1` into SWP00 pitch registers `0x0680/0x0681`.

This establishes the data path **pitch conversion routine → 16-bit RAM pitch shadow → SWP00 pitch word**. It does not yet fully identify the caller-side pitch units, octave/exponent normalization or all boundary/branch behavior in the H8 conversion routine. The expanded checker `tools/qs300_h8_pitch_audit.py` verifies both call sites, the result stores, the indexed table read and the routine code-window hash.

## Candidate population of the SWP00 RAM parameter shadow

A ROM-wide audit of aligned direct absolute H8 `MOV.B`/`MOV.W` accesses into RAM `0x611FA8–0x611FC3` finds 146 instructions: 81 stores and 65 loads (74 byte stores, 7 word stores, 59 byte loads and 6 word loads). The complete instruction inventory has canonical SHA-256 `9686aeb0119de18e64b38f26609e1ad8d3388c36b87c66ba8835354449a47b91`. This shows the shadow is read and written by multiple parts of the SubCPU firmware, not only by the previously identified transfer block.

Two short regions are especially relevant:

- Candidate A, `0x0B220–0x0B26C` (76 bytes), SHA-1 `c4f8a2c4ce3fa24df27202a08b6dab477c9abe99`. It reads byte fields at offsets `0x13` and `0x14` through `ER6`, and 16-bit fields at offsets `0x16`, `0x18`, and `0x1A` through `ER7`, then writes their pieces to shadow fields `0x611FA8/FA9`, `0x611FC2/FC3`, `0x611FBC/BD`, `0x611FBE` and `0x611FBB`.
- Candidate B, `0x0B8E8–0x0B940` (88 bytes), SHA-1 `7abd84823d2849587180f8aab49b83acedb706c4`. It writes `R6L/R6H` into `0x611FA8/FA9`, then copies bytes read through `ER6` offsets `0x07`, `0x08`, `0x0C`, `0x09`, `0x0A` and `0x0B` into `0x611FC2`, `0x611FC3`, `0x611FBB`, `0x611FBC`, `0x611FBD` and `0x611FBE`.

The ROM-wide aligned scan found no direct `BSR rel8`, `BSR rel16`, `JSR abs24` or aligned 32-bit pointer whose target equals either candidate window start. That is a negative result for *direct references only*: a containing routine, indirect dispatch, computed address or entry at another address is still possible. The source structures addressed through `ER6/ER7` have not been identified as factory voice or sample descriptors. These are candidate RAM-shadow population paths, not confirmed normal-playback call paths.

Reproduce the inventory with:

```sh
python3 tools/qs300_h8_parameter_shadow_audit.py /path/to/qs300.zip
```

## Reused channel-0 SWP00 diagnostic tone routine at 0x015556

A channel-0 diagnostic sample path is reached through two indirect-dispatch entries. Its left/right wrappers set the pan register to opposite extremes and call the same setup routine:

- At `0x01551A`, the wrapper writes `0x0F` to channel-0 pan register `0x5C1`, then branches to `0x015556`.
- At `0x015538`, the wrapper writes `0xF0` to channel-0 pan register `0x5C1`, then branches to `0x015556`.
- The normalized H8 code window `0x1551A–0x15556` has SHA-1 `0b088c4e709b474b765c1f87a306893abc873c33`; the shared setup window `0x15556–0x1563A` has SHA-1 `e7c63bee23fee44bb01ec6aa07a2cfa23b7ae589`.

The common routine writes the stream registers and copies eight parameter bytes from the ROM table beginning at `0x03F74C`. The individual H8 `MOV.B` load/store instruction pairs were checked at their exact program counters by `tools/qs300_h8_sample_test_audit.py`:

| Table byte | Value | SWP00 channel-0 register | Meaning |
|---:|---:|---:|---|
| `0x03F74C` | `0x00` | `0x140` | Start samples before loop, high byte |
| `0x03F74D` | `0x00` | `0x141` | Start samples before loop, low byte |
| `0x03F74F` | `0x01` | `0x6C0` | Loop sample count, high byte |
| `0x03F750` | `0xB9` | `0x6C1` | Loop sample count, low byte |
| `0x03F754` | `0x40` | `0x600` | Stream format: packed PCM12 |
| `0x03F751` | `0x07` | `0x601` | Sample address, high byte |
| `0x03F752` | `0xED` | `0x640` | Sample address, middle byte |
| `0x03F753` | `0x0A` | `0x641` | Sample address, low byte |

The SWP00 register map in MAME confirms the byte ordering: `0x601`, `0x640`, and `0x641` update the 24-bit sample address from high to low; format mode is `format >> 6`, where `1` is packed PCM12. Thus the actual diagnostic setup is:

- Wave ROM address: `0x07ED0A`
- Format control: `0x40` (packed PCM12)
- Samples before loop: `0x0000`
- Loop length: `0x01B9` = 441 samples
- Pitch word: `0x0800`
- Initial phase: `0x8000`

The eight table transfers and the complete 228-byte setup routine were verified against the supplied SubCPU ROM. The two Wave ROM chips also match MAME individually and assemble to the expected 4-MiB region. Decoding the 441 samples at `0x07ED0A` with MAME's packed-PCM12 algorithm gives peak magnitude 32768, RMS 23170.537, and a dominant DFT component at 1 kHz when rendered at 44.1 kHz with pitch `0x0800`. This identifies the routine as a left/right-pan diagnostic 1-kHz tone test.

**Correction to the earlier analysis:** the previous claim that this routine read PCM16 at `0x0A4000` with a `0x07ED` loop was incorrect. Those values do not match the verified H8 load/store instructions and table bytes. The verified diagnostic sample is at `0x07ED0A`, in packed PCM12 mode, with a 441-sample loop. Therefore the claimed overlap with community descriptor `0183` (compressed8 span beginning at `0x09F9C9`) is not established and must be removed from sound-engine decisions. Do not reinterpret descriptor `0183` based on this diagnostic routine: it is a separate test path, not the general factory Voice/Element/Key/Velocity translator.

The later helper at `0x01563A` modifies channel-0 decay/global-level registers for its release behavior. This routine is useful as a verified SWP00 register-programming example, but it does not by itself reveal the factory musical voice mapping.

Reproduce the check locally:

```sh
python3 tools/qs300_h8_sample_test_audit.py /path/to/qs300.zip
python3 tools/qs300_h8_mailbox_audit.py /path/to/qs300.zip
```

## Two 128-entry indirect-dispatch tables

The normalized SubCPU ROM contains a 1,024-byte block at `0x2F444–0x2F843`. It is more accurately described as **two adjacent 128-entry dispatch banks**, each holding 32-bit routine pointers:

| Bank | Base | Entries | Distinct destinations | `0x306E` fallback occurrences |
|---|---:|---:|---:|---:|
| Bank 0 | `0x2F444` | 128 | 84 | 42 |
| Bank 1 | `0x2F644` | 128 | 34 | 93 |

All 256 pointers resolve inside the 512-KiB SubCPU ROM. The most frequent destination in the combined block is `0x0000306E`, a repeated default/fallback handler candidate. This is a pointer table, not a 256-command index space.

### How the bank is selected

Three code paths load a byte from **SubCPU RAM address `0x611F03`**, compare the resulting value with `1`, and branch to the Bank 0 path when it is not equal:

| Code address | Instruction bytes | Operation |
|---:|---|---|
| `0x02324` | `6A21 0061 1F03 A101 462E` | `MOV.B @0x00611F03,R1H`; compare with 1; `BNE` to Bank 0 path |
| `0x0238E` | `6A21 0061 1F03 A101 460E` | Same RAM read/compare; `BNE` to Bank 0 path |
| `0x03026` | `6A2B 0061 1F03 AB01 461C` | Read the same RAM address; apply `DAS`; compare with 1; `BNE` to Bank 0 path |

The address is 32-bit: `0x0061` is its high word and `0x1F03` its low word, giving `0x00611F03`. MAME's H8H opcode table decodes the `0x6A2x` form here as `MOV.B abs32, Rn`, using both following words as the absolute address ([MAME H8 opcode table](https://github.com/mamedev/mame/blob/master/src/devices/cpu/h8/h8.lst)). The address `0x611F03` falls within the SubCPU RAM map `0x600000–0x61FFFF`, not the ROM image.

A ROM-wide aligned opcode scan found **13 direct absolute `MOV.B abs32,Rn` reads** of `0x611F03`, not just these three table selectors. The other ten read sites are `0x030DA`, `0x030E4`, `0x0319C`, `0x031A6`, `0x03298`, `0x04BB8`, `0x04DC8`, `0x0632E`, `0x08E50`, and `0x08F9A`. At `0x030DA/0x030E4` and `0x0319C/0x031A6`, the following instructions compare the loaded byte with `2` and `3`; at `0x03298` they compare with `1` and `3`. The remaining sites feed the value into subsequent logic. This is evidence that `0x611F03` is a shared mode/state byte used by several firmware paths; it should not be modelled as only a bank toggle. Exact high-level meanings of those consumers remain open. The expanded read-site inventory is emitted by `tools/qs300_h8_dispatch_table_audit.py`.

Thus the bank selection is **runtime-dependent**: the observed non-equal branch selects Bank 0 at `0x2F444`; a value of 1 selects Bank 1 at `0x2F644`. The third path performs a decimal-adjust instruction before comparing, so its exact treatment of non-binary values also needs to be preserved when reconstructing behavior. The static ROM dump cannot tell us the value stored at `0x611F03` during operation. The direct writer at `0x024A6` stores a value produced by the code described below; the semantics of the input stream and the reason this value is compared with 1 are still not known.

A direct absolute byte-store to this flag was also found at SubCPU PC `0x024A6`:

- `6AAC 0061 1F03` decodes as `MOV.B R4L,@0x00611F03`, i.e. it writes the low byte of R4 to RAM `0x611F03`.
- In the same routine, at PC `0x023FE`, `6A2C 0061 1666` loads a byte from RAM `0x611666` into R4L.
- The intervening routine performs additional arithmetic, memory accesses and conditional paths before the write, so the loaded byte cannot yet be assumed to pass through unchanged. The direct writer path also uses a separate byte-stream/counter path described below; the initial R4L read from `0x611666` gates/conditions the routine, but its exact semantic purpose remains open.
- A linear scan found this one direct absolute byte-store encoding to `0x611F03`. This does not exclude writes through indexed pointers, shared-memory copy routines or other indirect stores.

The checker `tools/qs300_h8_dispatch_table_audit.py` validates the byte-store signature at `0x024A6`, the three bank-table selector paths, and the complete 13-site direct absolute read inventory of `0x611F03`. This establishes one concrete writer and narrows the next task to tracing the code that computes R4L.

### Input-buffer lookup that produces the bank flag

The code immediately preceding the store gives a partial, concrete path for the written value:

1. At `0x02408`, the firmware reads the 16-bit counter from SubCPU RAM `0x61112C`, increments it, masks it with `0x03FF`, and writes it back. This is consistent with a 1,024-byte wrapping input-buffer index.
2. At `0x0241C`, the instruction `78 40 6A 28 00 61 11 32` loads a byte from `0x611132 + ER4` into `R0L`. The base address is in the SubCPU RAM region; the counter supplies the offset.
3. At `0x02450`, `R0L` is copied to `R4L`, zero-extended, shifted right four times and masked with `7`. The resulting index is `(R0L >> 4) & 7`.
4. At `0x02462`, a byte is loaded from ROM lookup table `0x2F844 + ER4` into `R4L`.
5. At `0x024A6`, that value in `R4L` is written to RAM `0x611F03`.

The same RAM area is used as a byte-stream buffer with independent read and write indices:

| Role | Firmware location | Operations |
|---|---:|---|
| Producer/write index | RAM `0x611130` | Updated at SubCPU PC `0x016FC`; incremented and masked to `0x03FF` |
| Buffer | RAM `0x611132–0x611531` | 1,024-byte indexed data area |
| Consumer/read index | RAM `0x61112C` | Updated at SubCPU PC `0x0EF42`; incremented and masked to `0x03FF` |

At PC `0x016FC`, the producer-side code increments ER1, applies the 10-bit mask, stores R0L to `[ER1 + 0x611132]` and writes the updated ER1 back to `0x611130`. At PC `0x0EF42`, the consumer-side code increments the 10-bit index at `0x61112C`, saves it, zero-extends it into ER6, then reads a byte from `[ER6 + 0x611132]`. These are complementary indexed write/read paths over a 1-KiB area and strongly support a circular byte-queue interpretation. The exact event/message source feeding the producer, queue-empty/full convention and byte-level protocol are not yet established.

### Provenance of the queue producer

The producer is connected to a SubCPU interrupt/mailbox path:

- The SubCPU vector-table entry at ROM offset `0x0040` contains `0x000014F0`, directing that vector to code at `0x014F0`.
- The handler reads a byte from the inter-CPU communication latch at SubCPU address `0x400000` into `R0L` at PC `0x0150C` (`6A28 0040 0000`).
- Two relative subroutine calls at PCs `0x01536` and `0x01542` resolve to the same queue-put helper at `0x016F4`:
  - `0x01536: 5C00 01BA` → `0x016F4`
  - `0x01542: 5C00 01AE` → `0x016F4`
- The helper uses the incoming byte in `R0L`, advances the write index, writes it into the indexed buffer and saves the index.

This establishes a concrete path from a MainCPU-to-SubCPU mailbox interrupt into the ring buffer. The MAME QS300 driver resolves the previously unknown interrupt source and latch behavior:

- MainCPU address map: `0x420000` is mapped to `mlatch_r` on read and `slatch_w` on write.
- SubCPU address map: `0x400000` is mapped to `slatch_r` on read and `mlatch_w` on write.
- `slatch_w(data)` stores the byte, marks the SubCPU latch full and asserts SubCPU input line 4.
- `slatch_r()` returns the latched byte; a side-effecting read clears the full flag and SubCPU input line 4.

The MainCPU ROM has direct `MOV.B r8l,@abs32` stores to `0x420000`; two code windows at `0x00F63A` and `0x00FA5C` are byte-verified. A full aligned opcode-pattern scan returns additional candidates, but these are treated as byte-pattern matches rather than 66 proven executed call sites. The read-only checker `tools/qs300_h8_mailbox_audit.py` verifies the CPU ROM fingerprints, the two MainCPU store windows, SubCPU vector/read/call sites and the unique direct absolute `MOV.B` store to `0x611F03`.

Thus the **interrupt source is established**: a MainCPU write to its mailbox latch causes the SubCPU interrupt, whose handler reads the byte and forwards it to the queue. What remains unresolved is the MainCPU command construction and the byte protocol's semantic meaning, as well as the exact branches leading to the two enqueue calls. Do not infer a command meaning from a single byte value without tracing its producer and consumer. See the [MAME QS300 driver](https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp) for the address-map and latch callback semantics.



The eight ROM lookup bytes at `0x2F844` are:

| Index | Value |
|---:|---:|
| 0 | 3 |
| 1 | 3 |
| 2 | 3 |
| 3 | 3 |
| 4 | 2 |
| 5 | 2 |
| 6 | 3 |
| 7 | 0 |

So this writer maps the bits 4–6 of the byte read from the RAM input buffer to one of `{0, 2, 3}`; this particular path does **not** produce `1`. That matters because the bank-selection branches select Bank 1 only when the effective RAM flag equals `1`. It suggests that another path or a different writer is needed to activate Bank 1, but that is not yet proven; the scan only covered direct absolute byte-store encodings and cannot rule out indirect writes.

The checker `tools/qs300_h8_dispatch_table_audit.py` validates the 10-bit counter update, the RAM input-byte read, the `(R0L >> 4) & 7` index-building sequence, the ROM map bytes and the direct write into `0x611F03`.



### How the handler index is formed

The surrounding block starts at `0x03000` with `0C8C 0C0E`: `MOV.B R0L,R4L` followed by `MOV.B R0H,R6L`. Thus the handler-index byte is passed into this block in `R0H`, copied into `R6L`, and then scaled at `0x03030`. The upstream caller that populates `R0H` has not yet been identified.

At `0x03030`, the code sequence is:

- `0CEB`: `MOV.B R6L,R3L`
- `1753`: `EXTU.W R3`
- `1773`: `EXTU.L ER3`
- `1033`, `1033`: `SHLL.L ER3` twice

This converts the handler-index byte in R6L into a 32-bit byte offset of `index × 4`, matching the four-byte pointer width. The code then loads from the selected table base plus ER3 into ER4. The same lookup block calls the resulting handler with `JSR @ER4`. MAME's H8H opcode definitions confirm `0x0100 0x78xx 0x6Bxx` as `MOV.L`, `0x5D40` as `JSR @ER4`, and the extension/shift encodings above ([MAME H8 opcode table](https://github.com/mamedev/mame/blob/master/src/devices/cpu/h8/h8.lst)).

### What the two sample-test pointers tell us

Bank 0 contains two adjacent special entries:

| Bank 0 slot | Pointer | Target |
|---:|---:|---|
| 118 (`0x76`) | `0x0001551A` | Left-pan SWP00 sample-test wrapper |
| 119 (`0x77`) | `0x00015538` | Right-pan SWP00 sample-test wrapper |

The target bytes at these addresses match the exact left/right wrapper signatures previously traced. Both wrappers set opposite channel-0 pan values, then call the common channel-0 sample setup routine at `0x15556`. In Bank 1, the corresponding slots 118 and 119 both point to `0x0000306E`, the default/fallback candidate.

A raw aligned scan found no direct `BSR rel8`, `BSR rel16` or `JSR abs24` references to the two wrappers; the code-table lookups explain why direct-call xrefs were absent. The same scan confirms direct calls to the common setup routine at `0x1552A` and `0x15548`, and to the release helper `0x1563A` at `0x1552E` and `0x1554C`. This is a raw byte-pattern scan, not a full control-flow graph.

The read-only checker `tools/qs300_h8_dispatch_table_audit.py` now verifies the ROM fingerprint, both 128-entry banks, the SubCPU RAM `0x611F03` bank-selection sequences, the `R6L × 4` index formation, six table-access instruction windows and the known handler signatures:

```sh
python3 tools/qs300_h8_dispatch_table_audit.py /path/to/qs300.zip
```

**Evidence boundary:** the two banks, their pointer values, the absolute-RAM operand and its comparison/branch instruction sequences, the handler-index scaling/input instructions, and the known handler signatures are verified in the supplied ROM. The R4L calculation before the direct write at `0x024A6`, the code that initializes RAM `0x611666`, any indirect writers to `0x611F03`, the upstream caller that supplies the handler index in `R0H`, and the product-level meanings of other handler slots still need to be traced. This is a firmware routine-dispatch table, not a proven QS300 voice/program map.

## MEG profile and parameter maps

The normalized SubCPU ROM contains static MEG index tables and parameter paths. The extracted audit identifies the constant-index writer at `0x027732`, offset-index writer at `0x027908`, global MEG control writer at `0x027F7A`, and profile dispatcher at `0x027FF2`. Three indexed profiles plus a fallback select 16-bit offset/constant register indices. The table locations and index groups are documented in [QS300 MEG firmware maps](qs300-meg-firmware-maps.md).

These maps establish destinations and some parameter conversion paths, not the runtime coefficient words. The extracted audit has `runtime_values_extracted = false` and `complete_meg_image_extracted = false`; values depend on live SubCPU RAM and current effect/part state. The project models the SWP00 MEG byte register window and now includes a MAME-derived post-AWM2 MEG processor. The processor is connected to the renderer's summed dry/reverb/chorus/variation buses, but remains in dry-bypass until a complete firmware-derived image (64 offset words, 192 constant words and the control byte) is loaded.

## MEG selector and ROM record loader

The SubCPU MEG data loader resolves selectors from RAM `0x60004D` and `0x60004E` through two overlapping ROM lookup views at `0x38BD2` (76 bytes) and `0x38BDF` (63 bytes). Each lookup returns record ID `0–10`. The loader then selects a 72-word record at `0x70B94 + ID × 0x90` or a 38-word record at `0x70DD4 + ID × 0x4C`. The exact map and record fingerprints are listed in [QS300 MEG ROM record pools](qs300-meg-rom-records.md).

The record widths match the two coefficient/offset register-list shapes (45+27 and 28+10 words), but some routines load subsets or perform additional parameter conversions. Individual word-to-register meanings still require call-path tracing. No full DSP program or live RAM state is claimed here.

## Inter-CPU mailbox evidence

The startup code also polls its H8 status register at `0xfffff6`. MAME confirms that the SubCPU mailbox read at `0x400000` is the side-effecting read of the MainCPU-to-SubCPU latch: it acknowledges SubCPU input line 4. The handler at `0x14F0` then places the byte into the 1-KiB input queue at `0x611132`.

The MainCPU sender side is now traced to two byte-send loops:

- The loop at `0x00F61C` calls a setup helper, polls H8 status byte `0xFFFFD3` (bit 6) until the mailbox is ready, reads the next byte through its buffer pointer, writes that byte to `0x420000`, and advances its pointer/counter state. Its exact 44-byte code window matches SHA-1 `dec1687c35a4a0e8e7bb901acf7dfca0d40838d1`.
- A second loop at `0x00FA46` uses a separate RAM buffer path, performs the same status-bit handshake, and writes the next buffered byte to `0x420000`. Its 44-byte code window matches SHA-1 `9c576f2b817587444f5c7ece5b297a03d606c0a3`.

Three aligned ROM patterns at `0x003BE2`, `0x003C0E`, and `0x003C3C` resemble setup of a four-byte transfer and a pointer to RAM buffer `0x006042C0`, followed by a call-shaped encoding for `0x00F61C`. However, I have not confirmed an executed incoming control-flow edge to these addresses, so they remain **packet-call candidates**, not proven callers. The four bytes are prepared dynamically around these sequences; their command meaning is not decoded. The read-only checker `tools/qs300_h8_mailbox_audit.py` verifies both sender code windows and the three packet-call candidate byte patterns, while explicitly reporting that reachability is unproven.

Elsewhere, a command-processing loop checks for byte value `0xB0`, then reads additional bytes and compares one against `0x31` or `0x30` before further dispatch. These constants are now known to be consumed from the same firmware environment, but their command semantics and their relationship to the queued bytes are not yet proven.

## MEG implication

MAME's `src/devices/sound/swp00.cpp` contains the SWP00 AWM2 path and a re-creation of the internal MEG effects program. Its comments describe 192 steps and four selectable Variation variants. The project has now ported this MEG post-AWM2 path (Variation, Chorus, Reverb, delay memories and fixed-point LFO processing) under the MAME BSD-3-Clause license. The processor is connected to the reference renderer, but stays bypassed in normal plug-in use until the exact runtime 64 offset words, 192 constant words and control byte are recovered and loaded. This is a DSP implementation milestone, not a recovered factory effects preset.

## Next reverse-engineering steps

- Trace calls and branches from both reset entries into the first complete initialization routines.
- Classify the SubCPU ROM tables referenced during SWP00 setup and separate defaults from per-voice data.
- Resolve the SWP00 register fields for sample format/address/start/loop/pitch, envelopes, filter, LFO and routing.
- Trace the H8 pitch/tuning accumulator and the conversion into the SWP00 pitch word.
- Recover the complete MEG runtime register image from SubCPU/RAM traces, validate the candidate ROM-record word ordering, and enable the already-ported DSP only with verified coefficients.
- Keep all ROM images and private extracted tables outside Git.
