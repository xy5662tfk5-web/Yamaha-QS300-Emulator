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

## Inter-CPU mailbox evidence

The SubCPU startup code also polls its H8 status register at `0xfffff6` and reads the Main/Sub communication latch at `0x400000`. In the observed command loop, it checks for byte value `0xb0`, then reads additional bytes and compares one against `0x31` or `0x30` before dispatching further work. The exact command meanings are not yet established, but this confirms an active byte-oriented mailbox protocol that must be reconstructed for the QS300 host-control layer.

## MEG implication

MAME's `src/devices/sound/swp00.cpp` contains an implementation of the SWP00 AWM2 path **and** the MEG effects processing. Its source comments describe the MEG as an internal fixed program with 192 steps and four selectable variation variants; MAME documents that internal program as not directly dumpable and implements a re-creation. The current QS300 project has only the MEG register-file mirror, not this audio-processing code. Therefore, a full MEG reference implementation is available to port, but it is not yet part of this repository's renderer. Preserve the MAME BSD-3-Clause license if code is adapted.

## Next reverse-engineering steps

- Trace calls and branches from both reset entries into the first complete initialization routines.
- Classify the SubCPU ROM tables referenced during SWP00 setup and separate defaults from per-voice data.
- Resolve the SWP00 register fields for sample format/address/start/loop/pitch, envelopes, filter, LFO and routing.
- Trace the H8 pitch/tuning accumulator and the conversion into the SWP00 pitch word.
- Port the complete SWP00 path, including MEG, behind a QS300-specific adapter; then validate one dry voice before enabling effects.
- Keep all ROM images and private extracted tables outside Git.
