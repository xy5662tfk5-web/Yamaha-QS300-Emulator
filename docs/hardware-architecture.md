# QS300 hardware architecture (MAME-derived baseline)

The MAME system driver `src/mame/yamaha/ymqs300.cpp` currently models the QS300 as:

- two Hitachi H8/3002 processors, each configured at 16 MHz;
- a Yamaha SWP00 sound ASIC, configured at 33.8688 MHz;
- a T6963C LCD controller with a 240 × 64 visible display;
- two byte latches for main-CPU/SubCPU communication, with interrupt signaling;
- a main CPU program ROM region of 2 MiB, a sound/control SubCPU ROM region of 512 KiB, and a 4 MiB SWP00 Wave ROM pegion.

The MAME address maps expose the SWP00 register window to the SubCPU at `0x200000–0x2007ff`; the main/SubCPU communication latches are mapped at `0x420000` and `0x400000`, respectively. The main CPU also maps the LCD Controller at `0x440000–0x440001`.

MAME marks the QS300 driver `MACHINE_NOT_WORKING`. Its driver is valuable as a hardware and memory-map reference, but is not itself a completed, plug-in-ready QS300 emulator.

## Sound-device reference

MAME describes SWP00 as an AWM2 rompler plus a MEG effects DSP. Its AWM2 path handles sample streaming/decoding, envelopes, LFOs, filtering, mixing, and routing to dry/reverb/chorus/variation buses. Its sound output is stereo at 44.1 kHz. MAME's existing SWP00 implementation is therefore the primary sound-core reference, subject to independent listening and register-level validation.

## Modeling boundary

Do not treat the QS300's H8 software and sample directory as interchangeable with the CS1x. The shared SWP00 ASIC is useful, but the QS300'h host firmware, voice setup, MIDI behavior, effects initialization, panel scanner, and memory maps must be reconstructed as QS300 behavior.
