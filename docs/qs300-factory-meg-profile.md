# QS300 factory MEG profile and wet-send path — first ROM-backed stage

Date: 2026-12-24

## Implemented from verified SubCPU ROM

The first factory MEG image is built per Normal Voice using the H8 profile
loader's three record families:

- Family A: Variation Type selector resolved through ROM 0x6FF6E/0x6FFA0,
  selector table 0x38BD2, records at 0x70B94 with a 0x90-byte stride.
- Family B: selector table 0x38BDF, power-on selector 1, records at 0x70DD4
  with a 0x4C-byte stride.
- Family C, mode 0: selector table 0x38BEE, power-on selector 1, records at
  0x70FE8 with a 0xD4-byte stride.
- Constant-register maps are read from 0x72E0C, 0x72E54 and 0x72E7A.
- Offset-register maps are read from 0x72E39, 0x72E70 and 0x72EC9.
- The H8 offset-bias map is at 0x38C48. Codes 1 and 2 add 0x6A34 and 0x83F2
  using 16-bit addition, matching routine 0x27908.
- The post-pass from 0x27B18 applies 0x0200 minus the current value to three
  MEG output-ramp words whose indices come from ROM 0x730CC.
- The 128-byte AWM2 wet-send attenuation curve is loaded from 0x2E602.

The renderer caches a profile for each of the 128 factory Normal Voices and
loads the selected profile into the existing SWP00 MEG DSP on program changes.
Factory Common Reverb and Chorus values are converted with the verified ROM
attenuation curve before reaching SWP00 send registers.

## Deliberate limits

This is not yet the complete original effect path. The exact per-note H8 send
expression also depends on the selected 30-byte sample record and the expanded
per-note structure, including the 0x2F1C3 correction and state flags at
0x600372/0x600373. That resolver-to-Element linkage is still being traced.
Variation Send therefore remains muted. The current profile loader also only
implements Family-C mode 0, the power-on mode; alternate modes 1, 2 and 3 and
all auxiliary parameter tables still need to be added and compared. The MEG
image is ROM-backed, but full factory effect parity still requires those paths
and audio comparison against hardware.
