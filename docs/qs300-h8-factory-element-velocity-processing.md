# QS300 H8 factory Element velocity processing

Date: 2026-12-30

## Confirmed factory Element setup path

The normalized SubCPU ROM contains a factory Element setup block at
`0x0537C..0x054C6`. Its three direct calls are verified as follows:

| Call PC | Target | Operation established by input reads |
|---:|---:|---|
| `0x053E8` | `0x055B2` | PEG rate key scaling |
| `0x053F0` | `0x055F8` | PEG rate velocity sensitivity |
| `0x053F8` | `0x05694` | PEG depth velocity sensitivity |

The first helper reads factory Element bytes `+0x16` and `+0x17`, and the
normalized key at RAM `0x611564`. It writes a per-key derived byte into the
runtime Element object at `+0x56`.

The second helper reads Element byte `+0x15` and H8 velocity at
`0x611565`; it writes the intermediate rate-sensitivity result to runtime
Element `+0x57`. The third helper reads Element byte `+0x14` and the same
velocity byte; it writes its intermediate depth-sensitivity result to
runtime Element `+0x58`.

The instruction streams show that the signed sensitivity byte is centered
around `0x40`, scaled by a fixed integer factor, and multiplied by either
velocity or its inverse branch (`0x80 - velocity`). The PEG level path uses
the firmware constant `0x24` and an additional 16-bit shift before extracting
the result byte. The exact signed rounding/wrap behavior should be kept at
the instruction level; these calculations are not replaced by a floating
point approximation.

## FEG velocity sensitivity

Two additional H8 blocks use factory Element FEG sensitivity fields:

| Code range | Factory Element input | Runtime write |
|---|---|---|
| `0x058F2..0x05934` | `+0x2D`, velocity at `0x611565` | runtime Element `+0x5B` |
| `0x059F2..0x05AD4` | `+0x2C), selector at `+0x06`, velocity at `0x611565` | output object `+0x2E` |

The FEG rate helper centers sensitivity at `0x40), multiplies by
`0x10), selects velocity or `0x80 - velocity` according to the sign branch,
and stores the extracted result byte. The FEG depth helper selects one of the
ROM tables at `0x39D04` or `0x39D84`, then combines the selected curve and
the FEG velocity-level sensitivity. The full table semantics and the later
consumer of output-object `+0x2E` still need to be traced.

## Element velocity curve / filter response

The H8 block at `0x05CF0..0x05E16` uses:

- RAM velocity `0x611565`;
- factory Element `+0x22` (the parsed filter velocity-sensitivity byte);
- factory Element `+0x42` (the parsed velocity-curve selector);
- ROM lookup regions beginning at `0x39E04`, `0x2E712), and `0x2E502`.

It writes a derived velocity-related byte to the dynamic Element object at
`+0x51), plus a separate key/velocity state at `+0x49). This is a real
factory Element-specific path, but the table output has not yet been traced
through to a final SWP00 register. The code therefore does **not** yet use
these values to scale the current renderer's `registers[14]` level.

## Two distinct PartState velocity normalizers

The event-processing path calls H8 routine `0x06468` from `0x04896`.
It reads velocity at `0x611565`, PartState `+0x0C) depth and `+0x0D)
offset, then writes the normalized value back to `0x611565`:

```
scaled   = (velocity * depth) >> 6
adjusted = clamp(scaled + 2 * (offset - 0x40), 1, 127)
```

A second code window at `0x05FC0..0x06028` has the same fixed-point arithmetic
but chooses the sensitivity pair differently. If selected PartState byte
`+0xE3` equals 1, it reads depth/offset at `+0x0D/+0x0E` from the object
pointed to by RAM `0x60FDAE`; otherwise it uses PartState `+0x0C/+0x0D`.
This second window is verified in ROM, but its dynamic call/dispatch context
has not yet been established, so it is not treated as interchangeable with
the known `0x06468` Note On call.

The JUCE capture package now accepts an explicit manifest key:
`velocity_stage=pre_normalization`. Only that declaration permits the
precomputed PartState result to replace host Note On velocity. The default,
`unknown`, and `post_normalization` paths keep the captured velocity
unchanged, preventing a second application when `ram.bin` was captured after
H8 normalization.

## Audit and evidence boundary

Run the ROM-only audit against the extracted ROM directory or the QS300 ZIP:

```sh
python3 tools/qs300_h8_factory_element_velocity_audit.py /path/to/qs300-roms
```

The audit fingerprints the raw MAME SubCPU ROM, verifies the normalized
image hash, verifies the factory Element builder's three call targets, checks
the code-window SHA-1 hashes, and checks the exact instruction anchors for
the parameter reads and intermediate writes.

The audit proves these ROM bytes and the listed runtime-object write sites.
It does not establish the lifetime/layout of every intermediate object, the
full meanings of the curve tables, or the complete mapping into the 16-byte
SWP00 AWM2 channel register image. That last link is required before these
fields can be safely wired into the factory audio path.
