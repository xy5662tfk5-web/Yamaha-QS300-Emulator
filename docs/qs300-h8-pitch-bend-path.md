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


## H8 key-dependent pitch coefficient path (2026-12-26; trace corrected 2026-12-27)

The normalized SubCPU ROM contains a key-dependent pitch helper at
0x0B3A2..0x0B3DB (58 bytes, SHA-1
0ae0782075892adb30e96920567cdc3f96a56b84). It selects one of two 128-word
big-endian coefficient tables:

- positive input: 0x2E2FC..0x2E3FB, SHA-256
  09b7c8d7f7d871cd95577118efb32ddc2663473d5407060bda5a8e09477156b5;
- negative input: 0x2E3FC..0x2E4FB, SHA-256
  8b8a95778e03b0a7f38f6be372b40d91d1c7d03699ca9549572cc3152b1d3261.

The helper selects the normalized key from the caller, except when global mode
at 0x60FDC0 equals 1, in which case H8 forces key 0x45 (69). It uses
MULXU.W and returns the upper 16 bits of the product. For negative input it
negates the 16-bit input, multiplies with the negative table, and negates the
full 32-bit product before returning its upper word.

There are two callers, and they do **not** construct their input identically.

### Caller 0x0BA0A: current Multipart Part Detune

The source of the bytes is now established from the H8 call chain:

1. At 0x06366 the note-setup code loads the current Part-state pointer from
   RAM 0x611558 and passes it as a stack argument to 0x0B81C.
2. 0x0B81C forwards that pointer to 0x0B94A.
3. 0x0B94A retrieves the forwarded pointer into ER4 (MOV.L @(24,ER7),ER4),
   then reads ER4+9 and ER4+10 at 0x0BA0A and 0x0BA10.
4. The caller computes
   (detune_msb << 8) + (sign_extend(detune_lsb) << 4) - 0x0800,
   with 16-bit wraparound, and adds the H8 table result to the pitch
   accumulator before the cents-to-SWP00 conversion.

Yamaha's official QS300 MIDI Parameter Change table identifies Multipart
offset nn09 as a two-byte Detune parameter, range -12.8..+12.7 Hz, default
08 00. Therefore Part-state bytes +0x09/+0x0A are the Detune MSB/LSB for this
caller. The firmware's subtraction of 0x0800 centers the documented default
08 00 at zero. This is Part Detune, **not** Factory Element PEG and not the
Factory Element Pitch Scaling Rate / Center Note parameter.

The selected sample-zone pointer at RAM 0x6115BA is a separate object used
elsewhere in 0x0B94A; it is not the source of the two Detune bytes above.

### Caller 0x0B324: alternate Part Detune path

The second caller at 0x0B324 also reads the current Part-state Detune bytes.
Its pointer chain is distinct but now verified:

1. At 0x068BA the note-setup code loads the current Part pointer from
   0x611558, pushes it as a stack argument and calls 0x0B19A.
2. 0x0B19A retrieves that argument into ER6, copies ER6 to ER1 and calls
   0x0B26C.
3. 0x0B26C copies incoming ER1 to ER5.
4. Therefore the reads at 0x0B324 and 0x0B328 are ER5+9 and ER5+10 of the
   same current Multipart Part-state record, not fields of a runtime voice
   slot or a sample-zone descriptor.

This caller constructs the input differently from 0x0BA0A. It loads Detune
MSB into R0H and Detune LSB into R0L, shifts R0L four times with SHLL.B
(8-bit wraparound; no sign extension), and adds 0xF800 with 16-bit wrap:
((detune_msb << 8) | ((detune_lsb << 4) & 0xFF)) + 0xF800.

Thus both call sites use the documented Multipart Detune bytes +0x09/+0x0A,
but the ROM contains two distinct fixed-point input constructions. The
0x0B324 path selects its note key from 0x6115B6 or ER4 according to global
mode, while the 0x0BA0A path uses 0x611564; the shared helper still applies
the global-mode-1 key-69 override.

### C++ implementation and evidence boundary

Swp00H8PitchKeyScale loads the two coefficient tables only from a verified
FirmwareRomSet (or an explicitly normalized 512-KiB SubCPU image), checks
their monotonicity and audited endpoints, and reproduces the H8 unsigned
multiply/full-width negation behavior. Two separate input helpers mirror
the two Part Detune call sites: part_detune_input_word() sign-extends the
low Detune byte, while part_detune_input_byte() models the SHLL.B
8-bit-shift/wrap path. Regression tests cover the distinction, including
the documented 08 00 Part Detune default.

## Captured H8 Note On integration

The primary 0x0BA0A Part Detune path is now connected to the explicit H8
capture Note On bridge. Before the event enters the bounded audio queue, the
producer:

1. Uses the packet's verified PartState slot selection, not the host MIDI
   channel number, to select the 0x120-byte PartState record.
2. Reads Detune MSB/LSB from offsets +0x09/+0x0A.
3. Reproduces the 0x0BA0A word-shift/sign-extension formula with
   part_detune_input_word().
4. Selects the coefficient using the captured 0x611564 normalized key and
   0x60FDC0 global mode, including the ROM's mode-1 fixed key 69.
5. Queues the resulting signed cent correction with the event. The audio
   callback receives only this precomputed integer-cent value and does no ROM
   lookup or H8 arithmetic.

ReferenceVoiceRenderer adds the correction to each started zone/Element's
base cents before the verified cents-to-SWP00 pitch conversion. It is retained
in the voice slot's base pitch state, so subsequent pitch-wheel updates preserve
the Part Detune correction. It can be applied with valid effect-send
attenuation or independently when the send branch is unavailable.

This bridge is deliberately limited to explicitly captured H8 mailbox events.
Ordinary host MIDI still has no inferred Yamaha PartState slot, Detune bytes,
routing trailer or internal key. The alternate 0x0B324 caller is separately
implemented and tested as an 8-bit low-byte shift/wrap conversion, but is not
yet wired into the renderer because its alternate key source has not been
captured and joined to this host note context.

The separate Factory Element Pitch Scaling Rate / Center Note mapping is not
a substitute for this H8 Part Detune table path. This integration recovers one
verified Part Detune contribution, not all PEG/FEG/key-scaling operations or
hardware-identical factory voice tuning.

Official reference: Yamaha QS300 Sound Lists and MIDI Data, MIDI Parameter
Change table (MULTIPART), Detune entry nn09:
https://data.yamaha.com/files/download/other_assets/6/320956/QS300E2.pdf
