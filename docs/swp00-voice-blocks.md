# SWP00 per-channel AWM2 blocks

Status: host-independent block implementation, not a complete SWP00 device.

## Implemented blocks

`Swp00VoiceChannel` follows the per-channel register layout documented by MAME's SWP00 implementation:

| Register | Block | Function |
|---|---|---|
| 0x20–0x22 | Filter | Q/K information and filter sweep speed |
| 0x23–0x25 | LFO | Amplitude/filter modulation, rate/shape and pitch modulation |
| 0x26–0x29 | Envelope | Attack speed/level and decay/release speed/level |
| 0x2A–0x2F | Mixer | Reverb, dry, chorus, variation, global gain and pan |

The channel code implements the SWP00 interpolation-step timing, envelope state machine, Chamberlin-style low-pass filter update, LFO phase/modulation, and volume/pan/send gain paths. Signed fixed-point shifts are made explicit for deterministic C++ behavior.

## Processing order

The interface intentionally matches the SWP00 channel update order:

1. Call `advance_lfo()` once for the output sample.
2. If the voice envelope is active, use `modulation.frequency` in `Swp00SampleStream::next()`.
3. Pass the decoded sample, output-sample counter and same modulation state to `process_sample()`.
4. Route the returned dry/reverb/chorus/variation buses to the system mixer/MEG stage.

The stream completion signal must be handled by the voice scheduler and should trigger the channel envelope release according to the programmed envelope state.

## Validation

CTest covers interpolation-step rates, disabled/enabled LFO behavior, a deterministic filter/mixer flow across all buses, and the envelope release state transition. The Release and ASan/UBSan local builds both pass.

## Limits / next work

- Per-voice register profiles in the current community bundle remain marked provisional. The code is not yet connected to those rows as authoritative factory voice settings.
- Exact pitch setup and sample-start/loop register translation still need H8 firmware evidence.
- The filter/envelope/LFO blocks need comparison against detailed MAME traces and hardware measurements.
- There is no 32-channel scheduler, voice stealing, MIDI part engine or complete SWP00 register bus.
- MEG effects are not implemented.
- This is not yet an audible QS300 synthesizer or an AU/VST/Standalone plugin.

## Source and attribution

The algorithmic reference is MAME `src/devices/sound/swp00.cpp` and its BSD-3-Clause license. Preserve the attribution and license notices in `THIRD_PARTY_NOTICES.md` for redistribution.


## Runtime integration

`Swp00VoiceRuntime` connects one streaming block to one per-channel AWM2 block set and performs the LFO/stream/filter/envelope/mixer sequence.

`Swp00DeviceCore` provides 32 independent voice slots and sums the seven dry/effect-send buses. This is only the AWM2 input mix: MIDI allocation, QS300 24-part control, MEG effects and final stereo output remain separate milestones.
