# QS300 SubCPU pitch curve: verified firmware path

Date: 2026-12-22

## Verified ROM table

The supplied **xq056e0.ic09** SubCPU image matches the MAME QS300 ROM fingerprint (512 KiB, CRC32 **FF0ED0F9**, SHA-1 **be80b5e7c701db708e435c2c825d562cf20a284e**). After the required per-chip H8 word swap, the normalized SubCPU image has SHA-256:

**3db13b212eb1dc412343ed350a4fdec7af0c5661b7ef000bddff6c3feb7753bf**

At normalized ROM address **0x2D99A** is a 1,201-entry, 16-bit big-endian mantissa curve. Its 2,402 bytes have SHA-256:

**827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8**

The first value is **0x0800** (0 cents), the final value is **0x0400** (1,200 cents), and all entries are monotone. Every entry matches:

**M[c] = round(2048 × 2^(−c / 1200)), c = 0…1200**

The normalized H8 code contains two calls to routine **0x09B14**:

- **0x0996A**: BSR rel16, with a decoded target of **0x09B14**.
- **0x0B388**: JSR abs24, with a target of **0x09B14**.

At **0x09B3A** the instruction bytes **78 10 6B 28 00 02 D9 9A** decode under the MAME H8/300H opcode table as a word load from the indexed 32-bit displacement **0x2D99A** (MOV.W @(0x0002D99A,ER1),E0). This links the routine to the verified table rather than merely finding a coincidental numeric sequence.

## Runtime integration

ReferenceVoiceRenderer can now load this curve from the normalized SubCPU vector exposed by a successfully verified FirmwareRomSet. The loader checks the 512-KiB size, every table entry, monotonicity, and the two endpoints before making the curve available.

When the firmware folder and RuntimeBundle are both loaded in the plug-in, note-on pitch words use this firmware curve. The converter:

1. Splits the cents offset into an octave shift and a 0–1,200-cent remainder.
2. Reads the corresponding mantissa from the firmware curve (interpolating only for fractional-cent offsets such as sample-rate compensation).
3. Applies the octave shift and normalizes the mantissa to the SWP00 pitch-word range.
4. Uses the previous floating-point calculation as a fallback only when no verified firmware curve has been loaded.

The renderer is replaced with a newly prepared instance when the firmware curve is attached, so the audio thread does not observe a partially written lookup table.

This improves pitch-word generation for the existing community/reference zones. It does **not** authenticate the zone catalog, recover the factory key/velocity maps, or finish decoding the entire H8 routine. Those remain separate tasks before claiming hardware-identical tuning.

## Reproduce

Run: python3 tools/qs300_h8_pitch_audit.py /path/to/qs300.zip

The tool is read-only and does not write or distribute ROM bytes.
