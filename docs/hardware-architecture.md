# QS300 hardware architecture (MAME-derived baseline)

The MAME system driver `src/mame/yamaha/ymqs300.cpp` models the QS300 with:

- two Hitachi H8/3002 processors, each configured at 16 MHz;
- a Yamaha SWP00 sound ASIC, configured at 33.8688 MHz;
- a T6963C LCD controller with a 240 × 64 visible display;
- byte latches for Main CPU/SubCPU communication and interrupt signaling;
- a 2-MiB Main CPU program ROM region, a 512-KiB sound/control SubCPU ROM region, and a 4-MiB SWP00 Wave ROM region.

The MAME address maps expose the SWP00 register window to the SubCPU at `0x200000–0x2007ff`. The Main/Sub communication latches are mapped at `0x420000` and `0x400000`, respectively. The Main CPU also maps the LCD controller at `0x440000–0x440001`.

The supplied `qs300.zip` has been checked against all five MAME sound/control ROM chip fingerprints and the optional LCD CGROM fingerprint. After applying MAME's `ROM_LOAD16_WORD_SWAP` transform to each H8 chip independently, the reset vectors identify Main CPU entry `0x001876` and SubCPU entry `0x000116`. See [firmware analysis](qs300-firmware-analysis.md).

MAME marks the QS300 driver `MACHINE_NOT_WORKING`. Its driver is a hardware/memory-map and device-behavior reference, not a complete plug-in-ready QS300 emulator.

## SWP00 sound device

MAME describes SWP00 as an AWM2 sample-playback engine with a MEG effects DSP. Its AWM2 side handles sample streaming/decoding, envelopes, LFOs, filtering, mixing, and routing to dry/reverb/chorus/variation buses. The reference output is stereo at 44.1 kHz.

The current project includes a host-independent SWP00 implementation for PCM16, packed PCM12, PCM8 and compressed8 streaming; per-channel AWM2 envelope/filter/LFO/mixer blocks; a 32-slot dry renderer; and a MAME-derived MEG processor connected after the AWM2 mix. The MEG model contains the four Variation branches, Chorus, Reverb, fixed-point modulation/interpolation and reference delay-buffer layout.

There is an important boundary between **DSP code** and **DSP configuration**. The project has recovered static MEG profile/index tables and ROM coefficient/offset record pools, but has not reconstructed the complete live 64-word offset / 192-word constant / control image produced by the QS300 SubCPU for each active effect/part state. The renderer therefore keeps the MEG path in dry bypass until a complete register image is loaded. Exercising the four Variation branches with neutral test coefficients is not evidence that the QS300's actual effects are reproduced.

## Host firmware and voice setup

The current project validates the ROMs and statically traces portions of the SubCPU reset path, its 32-slot initialization writes, one channel-0 sample/pan test routine, and MEG table writers. It does not execute either H8/3002 CPU. The general Voice/Element/Key/Velocity-to-SWP00 register translator, exact factory bank/program selection, full tuning path, inter-CPU command protocol and peripheral timing remain unresolved.

Do not equate the QS300's H8 software or sample directory with the CS1x. The shared SWP00 architecture is a useful reference, but the QS300 host firmware, voice setup, effects initialization, MIDI/part model, panel scanner and memory maps are QS300-specific.
