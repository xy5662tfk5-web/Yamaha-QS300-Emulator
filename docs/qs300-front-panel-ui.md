# QS300 front-panel UI

The first JUCE front-panel shell is in `ui/qs300_plugin.cpp`.

## Current UI pass

- Hardware-inspired QS300 panel frame and typography.
- LCD-style display with selectable VOICE / PERFORMANCE / MULTI / EFFECT pages.
- Six front-panel control-knob visuals labelled Cutoff, Resonance, Attack, Release and two Assign controls.
- Mode/edit button bank and a 52-key visual keyboard.
- Resizable editor with a 1000 x 610 default size.

## Build

The GUI is optional so the core remains dependency-free:

```sh
cmake -S . -B build-ui -DCMAKE_BUILD_TYPE=Release -DQS300_BUILD_JUCE_PLUGIN=ON
cmake --build build-ui --parallel 2
```

This fetches JUCE 8.0.6 and creates AU, VST3 and Standalone targets on macOS. The dedicated `.github/workflows/juce-ui.yml` workflow builds all targets on macOS 13 and runs the core tests.

## Important status

This is the first visual shell, not a completed instrument. The controls are currently panel artwork/page navigation; the audio processor intentionally outputs silence until the verified QS300 voice renderer, MIDI allocation and MEG effects path are connected. No fake oscillator or substitute preset engine is used. The next UI pass will replace the drawn controls with parameter-backed controls and connect program selection to the recovered voice catalog.
