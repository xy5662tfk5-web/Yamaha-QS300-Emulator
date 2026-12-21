# SWP00 streaming-block sample reader

Status: first host-independent sample decoding component. This is not a full SWP00 or QS300 sound engine.

## Implemented behavior

The C++17 component in `src/swp00_sample_stream.cpp` follows the SWP00 streaming-block behavior described in MAME's `src/devices/sound/swp00.cpp`:

- signed 16-bit PCM word reads;
- packed 12-bit PCM unpacking;
- signed 8-bit PCM expansion to 16-bit sample units;
- compressed 8-bit DPCM delta expansion, predictor, saturation and adaptation;
- the SWP00 15-bit fractional phase accumulator and 9-bit linear interpolation;
- one-shot completion and loop wrapping;
- bounds checking for every byte read and a bounded DPCM decode loop.

The QS300 reference catalog has PCM12, PCM8 and compressed8 records; the 16-bit mode is implemented as an SWP00 format, but no 16-bit entries were found in this specific catalog.

## Important address convention

The SWP00 address register is the loop-anchor address. The start register gives the number of samples before that anchor, so key-on starts at a negative relative sample position. The catalog probe converts a sample record's data start and loop metadata into this representation. PCM12 uses 1.5 bytes per sample; PCM8 and compressed8 use one byte per encoded sample.

## Executed validation

The `qs300_sample_probe` executable was run against the private, audited QS300 reference RuntimeBundle and real 4 MiB Wave ROM. Example diagnostic samples read successfully:

| Catalog record | Format | First decoded samples |
|---|---|---|
| `qs300-sample-0179-ao0000` | compressed8 | 0, 528, 888, 880, 384, 0, 96, 280 |
| `qs300-sample-0191-ao0000` | pcm12 | -240, -224, -176, -128, -64, -64, -80, -144 |
| `qs300-sample-0314-ao0000` | pcm8 | 0, 256, 0, -512, 0, 512, 0, -256 |

The probe uses a deliberately diagnostic fixed pitch so that sample stepping is easy to inspect. These values are not evidence of a correctly tuned factory voice or finished audio.

## Tests

CTest covers CRC32, PCM8 decode, fractional interpolation, packed PCM12 unpacking, compressed8 DPCM behavior and out-of-range read rejection. A separate AddressSanitizer/UndefinedBehaviorSanitizer build was also run locally without sanitizer findings.

## Not implemented by this component

This is only the SWP00 stream block. It does not implement the other SWP00 blocks or register bus:

- AWM2 pitch/register setup from QS300 voice descriptors;
- envelope and release behavior;
- filter sweep and filter state;
- LFO amplitude/frequency modulation;
- per-channel gain, pan and dry/effect sends;
- the MEG Reverb/Chorus/Variation processing;
- QS300 H8 firmware voice setup, part/MIDI behavior or 32-note allocation.

Do not interpret a passing sample-stream test as an audible QS300 emulator. The next step is to recover exact QS300 voice-to-register setup, then implement the remaining SWP00 channel blocks and a deterministic dry-channel render test.

## Source and license note

The implementation is an independent host-side adaptation of behavior documented in MAME's SWP00 source. MAME is distributed under BSD-3-Clause; preserve the MAME attribution and license notices for any source code adapted from it. See `THIRD_PARTY_NOTICES.md`.


## AWM2 channel blocks now available

The companion \`Swp00VoiceChannel\` class implements the per-channel envelope, low-pass filter, LFO and mixer/send blocks addressed by registers 0x20–0x2f. It is deliberately separate from sample streaming: the caller advances the LFO, uses its frequency modulation for \`Swp00SampleStream::next()\`, then sends the decoded sample through \`process_sample()\` with the same modulation state.

This does not yet include the QS300 voice-register translator, the 32-channel scheduler, the MEG effects DSP or a complete audio renderer. See [\`swp00-voice-blocks.md\`](swp00-voice-blocks.md).
