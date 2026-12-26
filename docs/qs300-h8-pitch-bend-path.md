# QS300 H8 pitch-bend path

Date: 2026-12-23

## Firmware path recovered

The normalized SubCPU ROM establishes the following path:

1. The MIDI pitch-bend receiver at PC 0x021C8 combines the two 7-bit data bytes
   into a 14-bit value and stores it in the current part-state record at +0x78.
2. It calls the part pitch-bend updater at 0x09A6E.
3. The updater reads the part-state sensitivity byte at +0x23, centers it at
   0x40, multiplies by 0x0320 (800), centers the wheel at 0x2000, normalizes
   the positive endpoint to +0x2000, then performs a signed 16×16 multiply.
   The high word is stored at part-state +0xC8 as the pitch-bend correction
   in cents.
4. The note setup path at 0x0B26C adds this correction into the note's pitch
   calculation before calling the verified cents-to-SWP00 pitch converter at
   0x09B14. The converted pitch word is stored in the pitch shadow at
   0x611FC0.

The current part-state pointer is held at RAM 0x611558. The firmware iterates
32 records at base 0x60C5AE with stride 0x120; the pitch-bend routine operates
on the selected record.

## Exact integer conversion implemented in C++

The firmware arithmetic is equivalent to:

- signed_range = sign_extend(part[0x23] - 0x40)
- range_word = low_signed_16(signed_range × 800)
- wheel_delta = part[0x78] - 0x2000
- if wheel_delta >= 0x1FFE, set wheel_delta = 0x2000
- bend_cents = signed_high_word(range_word × wheel_delta)

The new helper swp00_h8_pitch_bend_cents() reproduces the 16-bit wrapping and
high-word operation, rather than using floating-point pitch-bend scaling.
The range code is derived from MIDI RPN 0/0 by adding 0x40 to the requested
whole-semitone sensitivity.

## MIDI and manual cross-check

Yamaha's QS300 Sound Lists and MIDI Data specifies:

- MIDI Pitch Bend is 14-bit; minimum 0, center 0x2000 and maximum 0x3FFF.
- RPN 0/0 Pitch Bend Sensitivity has range 0..24 semitones.
- The part parameter Bend Pitch Control has raw range 0x28..0x58 and default
  0x42 (two semitones).

The JUCE MIDI route now forwards Pitch Wheel messages to the renderer, applies
RPN 0/0 Data Entry MSB updates, and recalculates already-playing voices when
the wheel or sensitivity changes. Each active slot retains its base pitch
word and base cents so the H8-derived bend correction is added without
restarting the sample stream. A controller reset recenters the wheel while
preserving the stored sensitivity.

## Regression coverage

The C++ tests verify:
- sensitivity 0, 2 and 24 semitones map to part codes 0x40, 0x42 and 0x58;
- with the default 2-semitone setting, wheel endpoints produce -200, 0 and
  +200 cents, including the positive endpoint normalization;
- the 24-semitone endpoints produce -2400 and +2400 cents;
- a live SWP00 sample-stream pitch update changes the sample step without
  restarting the stream.

## Evidence boundary

This closes the MIDI pitch-bend component of the part pitch path. It does not
complete the factory note's base-pitch/root-key source, the per-note pitch
scaling tables at 0x2E2FC/0x2E3FC, PEG/key-scaling integration, or the rest of
the 16-byte AWM2 channel setup. The new renderer behavior is currently applied
to the community/reference RuntimeBundle path; it is not evidence that factory
voices are already playing through the complete reconstructed H8 setup.

Official reference: Yamaha QS300 Sound Lists and MIDI Data, MIDI RPN table and
Multi Part Parameter table:
https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf


## H8 per-note pitch-key coefficient helper (2026-12-26)

A second, key-dependent pitch path is now identified independently of the
factory Element Pitch Scaling Rate / Center Note parameter. The SubCPU helper
at 0x0B3A2 reads one of two 128-word coefficient tables at 0x2E2FC and
0x2E3FC, selects by pitch-input sign, uses MIDI key from 0x611564, and forces
key 69 when global mode at 0x60FDC0 is 1. Its caller builds the signed input
from selected-object fields +9/+10, then adds the returned correction to the
note pitch accumulator.

The C++ helper mirrors the exact unsigned 16x16 multiply, upper-word return,
and full-width negation branch. It is intentionally not connected to the
factory renderer until the object fields +9/+10 are semantically tied to
FactoryVoiceElement PEG data. The ROM audit tool checks the two table hashes,
helper/caller code-window hashes and call edges.

## Additional per-note pitch-key coefficient path (2026-12-26)

The normalized SubCPU ROM contains a separate key-dependent pitch helper at
0x0B3A2..0x0B3DB (58 bytes, SHA-1
0ae0782075892adb30e96920567cdc3f96a56b84). It selects one of two 128-word
big-endian coefficient tables:

- positive input: 0x2E2FC..0x2E3FB, SHA-256
  09b7c8d7f7d871cd95577118efb32ddc2663473d5407060bda5a8e09477156b5;
- negative input: 0x2E3FC..0x2E4FB, SHA-256
  8b8a95778e03b0a7f38f6be372b40d91d1c7d03699ca9549572cc3152b1d3261.

The lookup key is the normalized MIDI key from RAM 0x611564, except when
global mode at 0x60FDC0 equals 1, in which case H8 forces key 0x45 (69).
The helper uses MULXU.W and returns the upper 16 bits of the product. For a
negative input, it negates the 16-bit input, multiplies by the negative table,
then negates the full 32-bit product before returning its upper word. The C++
implementation reproduces that two's-complement fixed-point behavior exactly.

The caller at 0x0BA0A..0x0BA35 (44 bytes, SHA-1
68b473044ea08fe8b2178539b8cab575bacf7823) constructs the signed input from
selected-object bytes +9/+10:
(field9 << 8) + (sign_extend(field10) << 4) - 0x0800, with 16-bit wrap.
Its JSR abs24 at 0x0BA2C targets 0x0B3A2. Another caller at 0x0B360
uses BSR rel8 to the same helper.

Added Swp00H8PitchKeyScale loads these tables only from a verified
FirmwareRomSet (or an explicitly normalized 512-KiB SubCPU image), checks
monotonicity and audited endpoints, and exposes the exact H8 multiply plus
input-byte conversion. Tests exercise positive/negative products, signed
rounding, index 127, the global-mode key-69 override, field sign extension
and 16-bit wraparound.

**Evidence boundary:** this establishes the helper's algorithm, table contents,
caller and raw input fields. The semantic identity of selected-object bytes
+9/+10 as factory Element PEG or another parameter is not proven. Therefore
this helper is not yet wired into FactoryVoiceElement or the audible factory
renderer. Do not treat the separate six-code Factory Element Pitch Scaling
Rate / Center Note implementation as a substitute for this H8 table path.

