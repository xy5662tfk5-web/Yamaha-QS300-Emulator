# SWP00 32-channel AWM2 core

`Swp00DeviceCore` provides 32 independent AWM2 voice slots. Each slot owns one `Swp00VoiceRuntime`, which joins the sample-stream reader to the per-channel envelope/filter/LFO/mixer blocks.

For each output sample, every configured active slot is advanced once. The seven per-channel buses are summed using 64-bit accumulators and saturated to signed 32-bit outputs: dry left/right, mono reverb, chorus left/right and variation left/right.

The returned active-channel and fault-channel bitmasks identify live slots and any slot that attempted invalid Wave ROM access.

This is the SWP00 AWM2 input mixer, not the complete QS300 polyphony/MIDI allocator. It does not implement 24 multitimbral parts, voice stealing, MEG Reverb/Chorus/Variation DSP or final stereo output. These remain separate milestones.

CTest configures all 32 slots, starts their streams, renders one frame and checks that all channels remain active without memory faults. It also checks invalid channel indexes.
