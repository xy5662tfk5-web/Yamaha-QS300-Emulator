# QS300 hardware architecture (MAME-derived baseline)

The MAME system driver `src/mame/yamaha/ymqs300.cpp` models the QS300 with:

- two Hitachi H8/3002 processors, each configured at 16 MHz;
- a Yamaha SWP00 sound ASIC, configured at 33.8688 MHz;
- a T6963C LCD controller with a 240 × 64 visible display;
- two byte latches for main-CPU/SubCPU communication, with interrupt signaling;
- a 2 MiB Main CPU program ROM region, a 512 KiB sound/control SubCPU ROM region, and a 4 MiB SWP00 Wave ROM region.

The MAME address maps expose the SWP00 register window to the SubCPU at `0x200000–0x2007ff`. The main-CPU/SubCPU communication latches are mapped at `0x420000` and `0x400000`, respectively. The Main CPU also maps the LCD controller at `0x440000–0x440001`.

The user's supplied `qs300.zip` has now been audited against all five MAME sound/control ROM chip fingerprints. The reset vectors, after applying `ROM_LOAD16_WORD_SWAP`, identify Main CPU entry `0x001876` and SubCPU entry `0x000116`. See [firmware analysis](qs300-firmware-analysis.md).

MAME marks the QS300 driver `MACHINE_NOT_WORKING`. Its driver is valuable as a hardware and memory-map reference, but is not itself a completed, plug-in-ready QS300 emulator.

## Sound-device reference

MAME describes SWP00 as an AWM2 rompler plus a MEG effects DSP. Its AWM2 path handles sample streaming/decoding, envelopes, LFOs, filtering, mixing, and routing to dry/reverb/chorus/variation buses. Its sound output is stereo at 44.1 kHz.

The current MAME `src/devices/sound/swp00.cpp` implements both AWM2 and the MEG effects processing. The source comments describe MEG as an internal fixed program with 192 steps and four selectable variation variants; MAME re-creates that internal DSP behavior. The current QS300 project only has the MEG register mirror, not the audio DSP implementation. Port the MAME reference behind a QS300-specific interface while preserving its BSD-3-Clause license notices.

## Modeling boundary

Do not treat the QS300's H8 software and sample directory as interchangeable with the CS1x. The shared SWP00 ASIC is useful, but the QS300 host firmware, voice setup, MIDI behavior, effects initialization, panel scanner, and memory maps must be reconstructed as QS300 behavior.
