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

## Reused channel-0 SWP00 sample routine at 0x015556

A second, more specific register sequence was found in the SubCPU ROM. Two nearby wrapper routines set the channel-0 pan register to opposite extremes and branch to the same sample setup routine:

- At `0x01551A`, the wrapper writes `0x0F` to SWP00 pan register `0x2005C1`, then executes `BSR` at `0x01552A` to `0x015556`.
- At `0x015538`, the wrapper writes `0xF0` to `0x2005C1`, then executes `BSR` at `0x015548` to `0x015556`.

The common routine at `0x015556` calls two firmware helpers (`0x02A3EC` and `0x00508C`), loads the SWP00 base `0x00200000`, and programs channel 0 as follows. Addresses below are SubCPU addresses; the offsets in the middle column are relative to SWP00 base.

| SWP00 offset | MAME register group | Value / source |
|---:|---|---|
| `0x481`, `0x480`, `0x441` | LFO FMod, LFO speed, LFO LAMod | `0x00` |
| `0x400`, `0x401` | LPF info bytes | `0x27`, `0xFF` |
| `0x440` | LPF speed | `0x7F` |
| `0x4C0`, `0x4C1` | Attack speed / level | `0xFF`, `0x00` |
| `0x500`, `0x501` | Decay speed / level | `0x00`, `0x00` |
| `0x540`, `0x541` | Reverb / dry send | `0xFF`, `0x00` |
| `0x580`, `0x581` | Chorus / variation send | `0xFF`, `0xFF` |
| `0x5C0` | Global level | `0x00` |
| `0x680`, `0x681` | Pitch word | `0x08`, `0x00` (`0x0800`) |
| `0x100`, `0x101` | Initial phase | `0x80`, `0x00` (`0x8000`) |
| `0x140`, `0x141` | Start samples before loop | table bytes `0x03F74C`, `0x03F74D` = `0x0001` |
| `0x6C0`, `0x6C1` | Loop sample count | table bytes `0x03F74F`, `0x03F750` = `0x07ED` |
| `0x600` | Sample format/control | table byte `0x03F754` = `0x00` |
| `0x601`, `0x640`, `0x641` | Sample address, high to low | table bytes `0x03F751`, `0x03F752`, `0x03F753` = `0x0A4000` |

The routine then clears key-on group registers `0x08`, `0x09`, and `0x0A`, writes `0x01` to `0x0B`, and calls the SWP00 synchronization/helper routine at `0x02A3CA`. In the MAME SWP00 map, that final write keys on channel 0. The two wrappers therefore set left- or right-extreme pan before invoking the same single-channel sample path. They conditionally call a later helper at `0x01563A`; that helper writes `0xFE` to channel-0 decay speed, `0xFF` to decay level, and `0xFF` to global level.

### What this does and does not establish

This is strong evidence for a **single-channel AWM2 sample / pan test path** in the firmware. It is not evidence of a factory musical voice or of the general Voice/Element/Key/Velocity translator. Direct callsites to the two pan wrappers themselves have not yet been located; their outer dispatch may be indirect or the routines may be reserved for a diagnostic path.

There is also an important data-model conflict to preserve rather than hide: under the MAME register model, format byte `0x00` selects PCM16 and sample address `0x0A4000` is used directly. However, the private descriptor-derived `samples.psv` catalog records a compressed8 descriptor (`qs300-sample-0183-ao0000`) spanning `0x09F9C9–0x0A92CD`, which contains address `0x0A4000`. Thus this test reads a raw 16-bit interpretation from inside an address range catalogued as compressed8. It may be a deliberate diagnostic raw-ROM read; it must not be converted into a normal AWM2 sample descriptor without further proof.

A separate raw-data probe of the 2,030 PCM16 words beginning at `0x0A3FFE` (one pre-loop sample plus the `0x07ED` loop) has a broad dominant spectral peak near 1.52 kHz. This is consistent with a short test sound, but it is not a captured output from a QS300 and does not prove the audible hardware signal. With the MAME pitch formula, pitch word `0x0800` advances by one sample per 44.1-kHz output frame; the loop interval is about 46 ms.

A different code block at `0x009518` still has no direct absolute `JSR/JMP` or relative `BSR8/BSR16` reference found in the scanned SubCPU ROM. Its inverse-copy and 32-slot writes remain a separate candidate initialization/test block; indirect dispatch has not been excluded. Do not conflate it with the directly linked `0x015556` channel-0 sample routine.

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

Thus the bank selection is **runtime-dependent**: the observed non-equal branch selects Bank 0 at `0x2F444`; a value of 1 selects Bank 1 at `0x2F644`. The third path performs a decimal-adjust instruction before comparing, so its exact treatment of non-binary values also needs to be preserved when reconstructing behavior. The static ROM dump cannot tell us the value stored at `0x611F03` during operation. The direct writer at `0x024A6` stores a value produced by the code described below; the semantics of the input stream and the reason this value is compared with 1 are still not known.

A direct absolute byte-store to this flag was also found at SubCPU PC `0x024A6`:

- `6AAC 0061 1F03` decodes as `MOV.B R4L,@0x00611F03`, i.e. it writes the low byte of R4 to RAM `0x611F03`.
- In the same routine, at PC `0x023FE`, `6A2C 0061 1666` loads a byte from RAM `0x611666` into R4L.
- The intervening routine performs additional arithmetic, memory accesses and conditional paths before the write, so the loaded byte cannot yet be assumed to pass through unchanged. The direct writer path also uses a separate byte-stream/counter path described below; the initial R4L read from `0x611666` gates/conditions the routine, but its exact semantic purpose remains open.
- A linear scan found this one direct absolute byte-store encoding to `0x611F03`. This does not exclude writes through indexed pointers, shared-memory copy routines or other indirect stores.

The checker `tools/qs300_h8_dispatch_table_audit.py` validates the byte-store signature at `0x024A6` in addition to the three reads/comparisons. This establishes one concrete writer and narrows the next task to tracing the code that computes R4L.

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

This establishes a concrete path from a SubCPU vector handler and the inter-CPU mailbox latch into the ring buffer. It does **not** yet identify the interrupt's hardware source, the exact conditions selecting the two call sites, or the meaning of the queued byte values. The queue should therefore be treated as a firmware mailbox/event byte stream until those semantics are traced.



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

The SubCPU startup code also polls its H8 status register at `0xfffff6` and reads the Main/Sub communication latch at `0x400000`. In the observed command loop, it checks for byte value `0xb0`, then reads additional bytes and compares one against `0x31` or `0x30` before dispatching further work. The exact command meanings are not yet established, but this confirms an active byte-oriented mailbox protocol that must be reconstructed for the QS300 host-control layer.

## MEG implication

MAME's `src/devices/sound/swp00.cpp` contains the SWP00 AWM2 path and a re-creation of the internal MEG effects program. Its comments describe 192 steps and four selectable Variation variants. The project has now ported this MEG post-AWM2 path (Variation, Chorus, Reverb, delay memories and fixed-point LFO processing) under the MAME BSD-3-Clause license. The processor is connected to the reference renderer, but stays bypassed in normal plug-in use until the exact runtime 64 offset words, 192 constant words and control byte are recovered and loaded. This is a DSP implementation milestone, not a recovered factory effects preset.

## Next reverse-engineering steps

- Trace calls and branches from both reset entries into the first complete initialization routines.
- Classify the SubCPU ROM tables referenced during SWP00 setup and separate defaults from per-voice data.
- Resolve the SWP00 register fields for sample format/address/start/loop/pitch, envelopes, filter, LFO and routing.
- Trace the H8 pitch/tuning accumulator and the conversion into the SWP00 pitch word.
- Recover the complete MEG runtime register image from SubCPU/RAM traces, validate the candidate ROM-record word ordering, and enable the already-ported DSP only with verified coefficients.
- Keep all ROM images and private extracted tables outside Git.
