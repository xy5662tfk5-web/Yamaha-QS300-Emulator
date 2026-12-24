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

The helper returns exact H8 RAM coefficient shadows. It does not yet write
those six words into `Swp00MegRegisterFile`: the subsequent H8 MEG image
dispatcher at `0x190F6` and per-effect parameter handlers must be connected
before these values can be asserted as audible plugin MEG registers.
