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


## Factory AEG Release Rate → SWP00 release write

The normalized H8 call graph now closes the factory Element Release Rate path
through the actual SWP00 channel write. The evidence below is instruction-level,
not an inferred mapping from similar Yamaha chips.

### Runtime object and builder calls

The voice-slot allocator at `0x087AC..0x0881A` uses a runtime pool rooted at
`0x60FDCA`, with a stride of `0x9A` bytes. It calls the voice runtime
initializer at `0x06296`; the initializer calls the common factory Element
builder `0x0B81C` at `0x06376`. The builder receives three distinct inputs:
runtime voice slot (ER0), factory Element (ER1), and the third
PartState/context pointer on the stack.

The builder calls the AEG key-scaling helper `0x0BC08` and then the
key-on-delay update helper `0x0BCAE`. The AEG helper reads the normalized MIDI
key from RAM `0x611564`, Element `+0x45` (key-scale center) and `+0x44`
(key-scale depth), and stores its derived signed adjustment at runtime
`+0x4B`.

### AEG release-rate calculation

The AEG setup routine `0x11BAC` processes the four factory Element AEG rate
bytes in order: attack `+0x47`, decay-1 `+0x48`, decay-2 `+0x49`, and
release `+0x4A`. For release, it passes the raw Element `+0x4A) byte to
`0x11F70`.

The release helper consumes these values:

| Source | Use established by the instructions |
|---|---|
| Factory Element `+0x4A` | Base AEG Release Rate argument |
| PartState/context `+0x1C` | Signed modifier after centering at `0x40` |
| Runtime slot `+0x3F` | Context-dependent index into conversion table `0x3A302` |
| Runtime slot `+0x4B` | Key-scaling adjustment produced by `0x0BC08` |
| ROM table `0x3A302` | Converts the context/index pair to a rate floor |

The helper chooses the context-dependent table branch or the direct
PartState-modifier branch, adds the runtime key-scaling adjustment, clamps the
result to `1..0x3F`, then shifts it left once. The resulting even byte is
stored at runtime slot `+0x8A`. The same result is also copied to `+0x54).
Thus `+0x8A` is the *derived AEG release-speed value*; it is not the update
flag at `+0x86).

Runtime `+0x3F) is initialized by `0x129D4`: one branch indexes context
tables `0x3A66A` and `0x3A6EA) using the PartState/context selector at
`+0x03); the fallback branch writes `1`. The exact full lifecycle of this
context and all alternate mode branches remains part of the runtime-state
bridge, so the C++ renderer must not substitute a guessed constant here.

### Update gate is separate from the release payload

The AEG key-on-delay helper `0x0BCAE` reads factory Element `+0x46`, looks
up table `0x3A03C`, and stores the resulting **16-bit word** at runtime
`+0x86`. It also sets runtime byte `+0x43` to `0xFF` and increments the
global count `0x611D7F`. The word is not the Release payload and is not a
boolean byte flag.

The voice-pool refresh loop at `0x0A83C` calls updater `0x09D2A` for each
active runtime slot. In its helper `0x09D4C`, a nonzero word at `+0x86` is
cleared, the global count `0x611D7F` is decremented, and the function bypasses
the AWM2 Release-register write on that pass. When the word is zero, the helper
reads the independent Release payload from runtime `+0x8A` and writes it to
the slot's channel. The updater does not decrement the word numerically; the
full timing/lifecycle that clears or consumes this state still needs to be
reproduced before claiming sample-accurate Key On Delay.

The writer then performs all four observable actions:

1. Copies `runtime +0x8A | 0x80` to H8 shadow RAM `0x611FB3).
2. Writes that byte to the per-channel AWM2 register at channel offset
   `0x500`.
3. Writes `0xFF` to the paired per-channel register at offset `0x501), and
   mirrors it to H8 shadow RAM `0x611FB4`.
4. Sets runtime status byte `+0x47`.

### SWP00 register meaning

MAME's SWP00 source labels the per-channel envelope block as:

- `10100 ccccc 0`: decay speed;
- `10100 ccccc 1`: decay target.

The bit layout evaluates to byte offsets `0x500 + 2*channel` and
`0x501 + 2*channel`, exactly matching the H8 writes. MAME's envelope notes
state that SWP00 has no separate decay-2/release stage: release is initiated
by writing a new decay speed with bit 7 set and setting the target to
`0xFF`. This matches the H8 sequence `(+0x8A | 0x80), 0xFF`. The renderer
should therefore model this as a live AWM2 release write, not as another
attack/decay parameter loaded before key-on.

### Remaining implementation boundary

This closes the ROM-to-register mapping for the release transition, but it
does not yet mean the renderer has factory-correct release timing. To apply it
per voice, the renderer still needs the matching captured PartState/context
`+0x1C`, the H8-generated context selector used for runtime `+0x3F), and
the Element key-scaling result `+0x4B). The existing generic UI release
setting must remain a fallback for notes without a matching, stage-verified
H8 capture. The voice-specific release value should be applied on Note Off
(and sustain-pedal release), not globally across every active voice.

The ROM audit now checks the H8 code windows, call edges, object offsets and
all bytes that connect Element `+0x4A` to the AWM2 writes. It does not yet
reproduce the dynamic PartState/context construction or sample-exact update
scheduling in C++.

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


## Per-voice AEG Release context and SWP00 channel routing

The Release calculation uses an Element-specific context pointer, not just the
MIDI PartState record. The factory voice setup path loads up to four pointers
from H8 RAM locations `0x6115A2`, `0x6115A6`, `0x6115AA`, and
`0x6115AE`. Each non-null pointer is passed to the voice-slot initializer at
`0x087AC`. The initializer stores that pointer in the allocated runtime
voice slot at `+0x06`; the factory Element setup orchestrator later passes
the same pointer to the AEG builder. The Release helper reads context
`+0x1C), and the selector reads context `+0x01` and `+0x03`.

The selector path has three guards before it indexes the context tables:
runtime slot `+0x4A` must be zero, global H8 RAM flag `0x6115E6` must be
nonzero, and context byte `+0x01` must be below `0x40`. When the guards pass,
the firmware reads:
- `0x3A66A`: selector class, stored at runtime `+0x6D`;
- `0x3A6EA`: release conversion index, stored at runtime `+0x3F`;
- `0x3A76A`: global correction, written to H8 RAM `0x6115E7`.

When a guard fails, the observed fallback is runtime `+0x6D = 0x0E),
runtime `+0x3F = 1), and H8 RAM `0x6115E7 = 0`. The four table spans
are independently fingerprinted by the ROM audit.

The Release conversion at `0x11F70` starts from factory Element
`+0x4A), context `+0x1C), the per-slot conversion index at runtime
`+0x3F), the table at `0x3A302`, and the previously derived AEG key-scale
value at runtime `+0x4B`. The result is clamped to `1..0x3F), doubled,
and stored at runtime `+0x8A) (also mirrored at `+0x54)). This is still
a per-voice runtime result; it must not be replaced by one global Release
parameter or calculated without the selected context pointer.

The active-voice refresh loop at `0x0A83C` reads each active slot ID, computes
the runtime address as `0x60FDCA + slot_id * 0x9A`, and passes that same ID
to the register updater at `0x09D2A`. The updater addresses SWP00 channel
memory as `0x200000 + 2 * slot_id`, then writes the Release speed to offset
`0x500` and `0xFF` to offset `0x501`. The runtime slot ID and SWP00 channel
index therefore match in this verified Release path.

**Implementation boundary:** the ROM audit now verifies the per-Element
context-pointer inputs, selector guards and tables, runtime slot/channel
identity, and register writes. It still does not emulate the complete timing
and event ordering of the H8 voice refresh loop, nor does it prove the
mapping from a host MIDI Note Off to a captured H8 context when no H8 RAM
capture accompanies the note.


### Exact AEG key-rate scaling byte

The runtime value at `+0x4B` is not an estimate. H8 routine `0x0BC08`
computes it for the normalized note key and selected factory Element:

1. Read normalized key from RAM `0x611564`.
2. Subtract Element byte `+0x45` (AEG rate-scaling center) as a 16-bit
   unsigned-word operation.
3. Read Element byte `+0x44`, subtract `0x40`, and shift the 16-bit word
   left four times.
4. Execute `MULXU.W`; store byte `R0H` (bits 8..15 of the product's low
   16-bit word) into runtime `+0x4B`.

The Release helper sign-extends that stored byte before adding it to the
intermediate Release rate. This is why a signed interpretation is required
at the final addition even though the preceding multiply is unsigned and
16-bit-wrapped. A host implementation must preserve the 16-bit arithmetic,
not replace it with floating-point key tracking.


### C++ implementation status

`Swp00H8AegReleaseResolver` now reproduces the verified arithmetic for
runtime `+0x4B`, `+0x3F`, and `+0x8A`, including 16-bit wrapping,
signed key-scale addition, the positive-context ROM lookup and the separate
non-positive-context branch. It rejects missing H8 context and any calculated
ROM table offset outside the audited table span.

This resolver is a tested calculation component, not yet the renderer's
Note Off implementation. The next integration step must capture the four
Element-context pointers and their bytes, preserve the H8 Element-to-slot
association, and reproduce the `+0x86` Key On Delay/update lifecycle before
applying the per-Element values in the live voice renderer.
