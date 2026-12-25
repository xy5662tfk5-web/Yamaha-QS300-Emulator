# QS300 H8 PartState → MEG coefficient refresh

Date: 2026-12-24

## Recovered H8 routines

- `0x17CC6` computes base shadow words `0x600032`/`0x600034` from three selector
  lookups in ROM `0x705EE` and the parameter lookup at `0x7056E`.
- `0x17C98` clamps an input index to `0x7F` and returns a 16-bit coefficient
  from ROM `0x7046E`.
- `0x17B28` maps the Reverb scale through `0x2E582`, adds `0x08`, and updates
  `0x60000A/0x60000C` plus mirrors `0x600026/0x600028`.
- `0x17B96` maps the Chorus scale through `0x2E582`; when `0x600373==0`, it
  adds `0x10`; then updates `0x60000E/0x600010` plus mirrors `0x60002A/0x60002C`.
- The full dry/global-parameter refresh writes `0x600006/0x600008` from the
  two base words before rebuilding both wet coefficient pairs.
- All three entry points honor the `0x600344 != 0` update guard.

The C++ helper keeps all arithmetic in the same byte/word ranges as H8:
16-bit additions wrap, LUT indexes saturate at 127 only at the 0x17C98
coefficient lookup, and no floating-point approximation is used.

## Global selector 0x60FDBA

The source of the global selector is now separated into the two observed H8
paths:

- H8 `0x100BC` copies the selected voice descriptor byte `+0x04` directly
  into `0x60FDBA`.
- H8 `0x1514E` reads `0x611711`, multiplies the unsigned byte by `0xA3`,
  sign-extends the 16-bit product to 32 bits, performs signed division by
  `0x80`, stores the low result byte in `0x60FDBA`, then calls `0x11488`
  to update the 32 PartState contexts.

`Swp00H8GlobalMegSelectorResolver` keeps these paths explicit. For the
scaled path it records the unsigned product, the sign-extended dividend and
signed quotient, preserving the H8's 16-bit sign-extension behavior rather
than replacing it with floating-point scaling.

`ReferenceVoiceRenderer::apply_h8_global_meg_selector_refresh_all` joins
the global resolver to the part-context pass. It propagates the computed
global byte into all 32 context snapshots. Only the scaled `0x1514E` source
sets `refresh_all_32_part_contexts` and enters `0x11488`; the direct
descriptor copy from `0x100BC` updates the shared selector but does not
trigger a 32-slot pass. Tests verify both branches and that the direct-copy
path leaves the active MEG register image unchanged.

## H8 selector routing at 0x114D8

The initial `0x60034B/0x60034C` routing branch is now modeled by
`Swp00H8PartMegSelectorResolver`. Its explicit inputs are one full 0x120-byte
active PartState record, the descriptor memory referenced by PartState+0xBE
(only needed when PartState+0x07 is zero), and the global H8 bytes
`0x60FDBA`, `0x60FDC4`, `0x611C42`, `0x611C43`, plus busy byte
`0x600344`.

The first selector is calculated exactly from the disassembly:

- If PartState+0x07 is nonzero, `0x60034B = PartState+0x0B`.
- Otherwise the H8 reads a 32-bit big-endian pointer at PartState+0xBE,
  reads descriptor byte +0x1E, calculates
  `((0x80 - descriptor[0x1E]) * PartState[0x0B]) << 1` in 16 bits, and
  uses the high byte as `0x60034B`.

Two branches then stage the selectors and invoke the appropriate 0x60034C
setter:

- Special route: `0x60FDC4 == 1`, PartState+0xE3 == 1, PartState+0x07 == 0.
  H8 writes PartState+0x102 = 0x80, writes 0x60034B, then calls 0x1887E
  with PartState+0x7A. That setter writes 0x60034C and triggers the refresh
  only when `0x600344 == 1`.
- Mode-tag route (only if the special route was not selected):
  `0x611C42 == 0` and PartState+0x10D == `0x611C43`. H8 writes
  PartState+0x102 = 0x80, writes 0x60034B, then calls 0x17C72 with
  PartState+0x7A. That setter writes 0x60034C and triggers the refresh only
  when `0x600344 == 0`.

The resolver also reproduces H8's post-route arithmetic at
`0x1157C..0x115DC`. It calculates the first 16-bit
`(selector_60034B+1)*global_selector` product, then tests PartState+0x7A.
When nonzero, its incremented value is multiplied by the first result; when
zero, H8 explicitly clears R0. If the first selector byte is zero, the first
multiply is skipped and the secondary selector uses the incremented global
selector directly. The code preserves the low-word shift and SUBX carry
behavior, then writes the final low byte to PartState+0x11E. Special route A bypasses that scaling and writes
the incremented global selector low byte directly. PartState+0x102 remains
`0x80` for the selected mode-tag route; otherwise the post-route result is
written there too. These two RAM side effects are now applied to the mutable
single or 32-context snapshot.

The resolver reports whether 0x34B was written, which setter is selected,
whether the complementary busy gate allows 0x34C to be written, and whether
the MEG refresh is triggered. The generic `0x17CC6` refresh itself has no
internal `0x600344` guard; the setters own the gating. In particular,
`0x17C72` enters the refresh when busy is zero, while `0x1887E` enters it
when busy is one. The full `0x17CC6` routine calculates both Reverb and Chorus
blocks directly in either admitted case. By contrast, the partial Reverb/
Chorus helpers at `0x17B28` and `0x17B96` each check busy and return early
when nonzero. The resolver models the post-refresh logic through `0x115DC`, including
the writes to PartState+0x102 and +0x11E. The global `0x60FDBA` input is
resolved separately by the global selector resolver below.

`0x60034F` remains a separate H8 parameter: the caller at `0x00F2A` reads
runtime PartState+0x0E, substitutes `0x40` when zero, and passes it to setter
`0x17C24`. Reverb/Chorus scales `0x60034D/0x60034E` still use active
PartState offsets +0x0F/+0x10; context mirror offsets +0x13/+0x12 are distinct.

## H8 RAM shadow → MEG register transfer

The Part-MEG refresh routines do not pass these six values through the generic
image dispatcher at `0x190F6`. The recovered single-word transfer path loads
each H8 RAM word into `E0`, places the target MEG byte address in `R0`, and
calls `0x27702`. The resulting address map is:

| H8 RAM word | MEG byte address | Constant word index |
| --- | ---: | ---: |
| `0x600006` | `0x230` | 24 |
| `0x600008` | `0x21E` | 15 |
| `0x60000A` | `0x228` | 20 |
| `0x60000C` | `0x22A` | 21 |
| `0x60000E` | `0x206` | 3 |
| `0x600010` | `0x20C` | 6 |

`Swp00H8PartMegEffectRefresh` now exposes three corresponding commit methods.
A full `refresh_all` commits all six words; `refresh_reverb` and
`refresh_chorus` commit only their respective pairs, matching the H8 update
granularity. The writer uses the byte-addressed MEG register-file interface and
big-endian word order. Full `0x17CC6` transfers are committed after the
caller-side setter branch allows the refresh; partial Reverb/Chorus updates
remain suppressed by their own H8 busy guards.

The register image can now be consumed by the running effect path.
`Swp00MegProcessor::update_registers` replaces the offset/constants/control
words without clearing delay RAM, LFO phases, or filter histories.
`ReferenceVoiceRenderer` now provides `apply_part_meg_effect_shadow`,
`apply_part_meg_reverb_shadow`, and `apply_part_meg_chorus_shadow`. Each
copies the active program profile, applies the corresponding H8 RAM-to-MEG
transfer, and commits the new image to the running processor without a DSP
reset. Busy/no-update shadows do not touch the live register image. Invoke
these methods on the renderer's owning/audio thread, not concurrently with
`render_sample`.

The H8 full-refresh chain is available for one snapshot through
`ReferenceVoiceRenderer::apply_h8_part_meg_refresh`. The batch form
`apply_h8_part_meg_refresh_all` models H8 `0x11488`: it validates 32
0x120-byte PartState/descriptor snapshots, precomputes the eligible refreshes,
then commits them in ascending slot order like the firmware's
`0x60C5AE + index*0x120` loop. It also applies the per-context
`PartState+0x102 = 0x80` write for every route that reaches that instruction.
The final active MEG register image therefore reflects the last admitted
H8 update in the 32-context pass.

The single-snapshot chain is available as
`ReferenceVoiceRenderer::apply_h8_part_meg_refresh`: it resolves the
`0x114D8` selector route, maps active PartState +0x0F/+0x10 and the +0x0E
parameter (zero defaults to 0x40), derives `0x600373` from the exact
`0x28710` rule (busy -> 0; otherwise mode `0x43` -> 1; else copy
`0x6002A3`), supplies the selector bytes, runs the `0x17CC6` arithmetic,
and commits all six coefficients into the active MEG without resetting DSP
tails. It requires a caller-provided, correctly
captured PartState/descriptor/global snapshot and must run on the renderer's
owning/audio thread.

The remaining JUCE integration gap is delivery of the live H8 selector,
PartState and descriptor snapshots from the MIDI / PartState command path;
the current plugin does not emulate the H8 CPU or maintain a verified live
PartState RAM image. For per-note effects, `ReferenceVoiceRenderer` now
also offers `note_on_with_effect_sends`: it writes the four output values from
`Swp00H8EffectSendCalculator` into AWM2 registers `0x2A..0x2D` before key-on
(Reverb, Dry, Chorus, Variation), for both factory and reference zones. This
connects the calculated H8 attenuation bytes to the actual channel buses which
are summed into the MEG input. The renderer caller still must resolve the
note through `Swp00H8EffectRuntime::process_note` and pass the valid
`result.attenuation`; this per-note path is an explicit API, not an automatic
JUCE MIDI callback integration yet.
