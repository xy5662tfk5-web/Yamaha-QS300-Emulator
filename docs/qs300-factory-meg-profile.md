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
- The 16-word A/B/C auxiliary parameter blocks used by H8 0x203F8 are
  preserved from 0x72322, 0x724C2 and 0x726A2, with selector-dependent 0x20-byte
  strides. The two A-family algorithm selectors are read from 0x72DB2/0x72DB7.

The renderer caches the coefficient/offset image and raw A/B/C auxiliary blocks
for all 128 factory Normal Voices. It loads the coefficient/offset image into
the existing SWP00 MEG DSP on program changes and retains the auxiliary records
for the following H8 effect-expansion stage. These auxiliary records are not
claimed to be final DSP register values yet.
Factory Common Reverb and Chorus values are converted with the verified ROM
attenuation curve before reaching SWP00 send registers.

## Factory Voice Common commands preserved in the renderer

The factory Voice parser exposes the complete 61-byte Common block. The
playback resolver now retains the nine commands built by
`Swp00H8VoiceCommonMegCommandBuilder` in each `FactoryVoiceNotePlan`, and
`ReferenceVoiceRenderer` caches the command set for all 128 programs so the
active program's commands can be retrieved without reparsing the Voice ROM.

The command set includes:

- Common `+0x0F` Reverb Send → staging `0x60034D`, parameter ID 7/group 3.
- Common `+0x10` Chorus Send → staging `0x60034E`, parameter ID 8/group 3.
- Common `+0x11` Send Chorus To Reverb → staging `0x6002CC`, parameter ID 4/group 3.
- Variation parameters at `+0x14/+0x16/+0x18/+0x1A/+0x1C` and parameter 10 at `+0x1F`.

This is a data-preservation and routing-preparation stage only. The commands
have not yet been executed through the full H8 dispatcher at `0x190F6`, and
the cached commands are not final MEG coefficients. The next required block is
the missing parameter-range/RAM dispatch plus effect-specific register writes.

## Deliberate limits

This is not yet the complete original effect path. The exact per-note H8 send
expression also depends on the selected 30-byte sample record and the expanded
per-note structure, including the 0x2F1C3 correction and state flags at
0x600372/0x600373. That resolver-to-Element linkage is still being traced.
Variation Send therefore remains muted. The current profile loader also only
implements Family-C mode 0, the power-on mode; alternate modes 1, 2 and 3 and
the auxiliary blocks still require the H8 effect dispatcher (0x203F8/0x20F94
and its helper routines) to be translated before full factory effect parity
can be claimed. The current MEG image is ROM-backed, but full parity still
requires that expansion, exact per-note wet-send routing and hardware audio
comparison.


## Selector-record table bounds correction

Type/index lookup outputs are not final record IDs. H8 0x190F6 performs a second lookup: Family A reads the 45-byte map at 0x38BD2 and produces record IDs 0..10; Family B reads the 28-byte map at 0x38BDF and produces IDs 0..7. Family C uses a mode-specific map at 0x38BEE, 0x38C05, 0x38C08 or 0x38C11. The former A<4/B<7 guard rejected valid records, and the former A type branch had its 0..4 and 5..15 ranges reversed. Both are corrected. The current production overload still receives the A type/index pair and uses power-on Family-B selector 1 and Family-C mode 0 selector 1 until the runtime PartState snapshot is threaded through the renderer.


## H8 runtime Family A/B/C selector resolver

The runtime selector bytes are independent: A uses RAM 611BFE/BFF, B uses 611C12/13, C uses 611C28/29. H8 15FC2 resolves them to 60004D, 60004E, 60004F and 60004C. The C-family mode selects one of four record maps and record bases: mode 0 uses 38BEE / 70FE8 / 726A2; mode 1 uses 38C05 / 71904 / 72982; mode 2 uses 38C08 / 71B80 / 729E2; mode 3 uses 38C11 / 71ED0 / 72B02. H8 27F7A builds the DSP control byte as (600042 << 1) | (60004C << 6). The new loader overload accepts a complete Swp00MegRuntimeSelectors snapshot; the two-byte legacy overload remains only as a compatibility path with B/C power-on defaults.


The legacy FactoryVoice overload now obtains Family-B, Family-C and C-mode from the actual H8 power-on initializer blocks (global mode 0 baseline) via `Swp00H8MegSelectorResolver::resolve_power_on_defaults()`. It only overlays the supplied factory Variation Type into the Family-A type/index path. Callers with a captured H8 runtime snapshot should continue to use the explicit `Swp00MegRuntimeSelectors` overload; the default path does not model subsequent MIDI/SysEx selector changes.
