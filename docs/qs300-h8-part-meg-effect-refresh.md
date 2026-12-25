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

## Inputs and limits

The `60034B`, `60034C`, and `60FDBA` selector bytes are explicit inputs because
their Voice/part provenance is not yet fully connected. `60034F` is kept
separate from per-note Dry scale `PartState+0x11`: the H8 0x17CC6 caller updates
it through the distinct PartState field at `+0x0E`.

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
big-endian word order, and suppresses writes when the H8 `0x600344` guard
prevented the refresh.

The register image can now be consumed by the running effect path.
`Swp00MegProcessor::update_registers` replaces the offset/constants/control
words without clearing delay RAM, LFO phases, or filter histories. The
`ReferenceVoiceRenderer` exposes copy/update methods for the active program
profile so a caller can apply H8 refresh output and retain the current DSP tail.
Program changes continue to use the existing full `load_registers` path.

This does not yet make H8 PartState refresh automatic in JUCE: the live caller
still needs verified selector provenance and must invoke the refresh, commit
the resulting words into a copy of the active MEG register image, then pass the
image to `ReferenceVoiceRenderer::update_meg_registers`. The MAME-derived MEG
effect processor is already in the per-sample audio path; this update bridge
preserves its state while changing parameters.
