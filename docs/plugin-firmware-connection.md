# QS300 plugin and firmware connection

## Load the experimental voice RuntimeBundle

Extract the private RuntimeBundle folder so it contains runtime.ini, wave1.bin, samples.psv and voices.psv. In the plug-in, right-click the vector front panel and select “Load experimental QS300 RuntimeBundle...”.

The loader validates the bundle manifest, the 4 MiB Wave ROM CRC32 and the sample/voice table structure. It builds the selector map before the audio callback uses it. The bundle is loaded outside the audio callback. Subsequent MIDI notes use a 32-slot renderer; each note may start up to four matching AWM2 elements.

The reference selector namespace is Bank MSB 127, Bank LSB 0–8 and Program 1–128. MIDI CC 0 and CC 32 select the banks; Program Change selects the program. CC64 sustain is tracked per channel; CC123 is sustain-aware All Notes Off and CC120 is immediate All Sound Off. Note events are handled at their sample positions inside each JUCE audio block.

The current voice zones are community/reference data. Their 16-byte AWM2 register profiles are provisional, not confirmed factory Yamaha register writes. A MAME-derived SWP00 MEG processor is now connected after AWM2 and implements the four Variation modes, Chorus and Reverb. The plug-in remains in dry-bypass because this RuntimeBundle does not include the complete firmware-derived 64 offset words, 192 constant words and MEG control image; the renderer API accepts that full register image through `load_meg_registers()` when one is available. The AU and offline WAV renderer share the SWP00 DAC scaling from MAME: the pre-MEG accumulator is shifted by six bits and normalized to the 18-bit output range, rather than being treated directly as signed 16-bit PCM.

## Offline WAV probe

After building the core, render a 2-second dry WAV with one selected MIDI note:

~~~sh
./build/qs300_render_probe "/path/to/RuntimeBundle" 127 0 1 60 100 /tmp/qs300-c4.wav
~~~

Arguments are RuntimeBundle directory, Bank MSB, Bank LSB, Program (1–128), MIDI key (0–127), velocity (1–127) and output WAV path. The tool reports matched elements, peak/RMS and SWP00 stream faults. Non-zero output confirms an audible data path, not factory preset fidelity.

## Verify the original raw firmware ROM set

Right-click the panel and choose “Load QS300 firmware ROM folder...”. Select the directory containing:

- xq055e0.ic04 — 1 MiB Main CPU ROM
- xq320e0.ic24 — 1 MiB Main CPU ROM
- xq056e0.ic09 — 512 KiB SubCPU ROM
- xq057c0.ic10 — 2 MiB Wave ROM
- xq058c0.ic11 — 2 MiB Wave ROM

The loader verifies each raw chip CRC32, applies the H8 16-bit word swap, and verifies assembled Main CPU, SubCPU and Wave region fingerprints. Optional t6963c_0101.bin LCD CGROM is also checked when present. ROM bytes remain local and are never committed.

Important: this raw-ROM loader verifies and retains the original chip images; it does not yet execute H8/3002 firmware or synthesize factory Voice descriptors. The playable experimental path is currently the separate community/reference RuntimeBundle.

## Build

The core is built with the normal CMake target. Set QS300_BUILD_JUCE_PLUGIN=ON to fetch JUCE and build AU, VST3 and Standalone. The macOS workflow targets Intel x86_64 and macOS 12.0 or later.
