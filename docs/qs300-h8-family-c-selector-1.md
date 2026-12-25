# QS300 H8 Family-C selector-1 group-2 power-on default

Source: verified normalized SubCPU ROM `xq056e0.ic09`.

The group-2 dispatch path at H8 `0x190F6` uses Family-C mode and selector
fields. In mode 0, selector 1 resolves through the 22-entry table at
`0x72CC2` to handler `0x254E0`. This is distinct from Family-B group 1
selector 1, which enters `0x1A11E` through the `0x60004E` mode byte.

The `0x254E0` power-on (`R0L=0xFF`) path sets the MEG update guard,
invokes sub-IDs 0 and 2, then calls `0x255D8`. That subroutine loads
`0x0200`, calls `0x1BE2A`, and writes the same calculated value to the
destination indexes in ROM bytes `0x730A7` and `0x730A4`.

The exact conversion is the Family-C multiplier:
`(uint16_t)(coefficient[mode * 23 + selector] * 0x0200) >> 6`, followed
by the H8 signed-word semantics in the helper. For the verified QS300 ROM,
mode 0 / selector 1 has coefficient `0x2D`, so the result is
`(0x2D * 0x0200) >> 6 = 360`. The destination indexes are 184 and 178.

This power-on pair is implemented by
`Swp00H8MegFactoryVoiceApplier::apply_family_c_selector1_default_pair()`
and is now applied to factory MEG profiles after the base profile is loaded.
It is separate from the Family-B group-1 selector-1 applier.

The deeper sub-IDs 0 and 2 at `0x254E0` call `0x1BEBC` and
`0x1FE62` to expand auxiliary Family-C values. Those double-precision
conversion paths are not yet ported, so the two-register default pair is
not a complete Family-C selector-1 MEG image.
