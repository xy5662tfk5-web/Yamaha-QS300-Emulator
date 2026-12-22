# Reference RuntimeBundle validation report

Date: 2026-12-22

## Input and inventory

The private RuntimeBundle was supplied separately from the public source repository. Its files are intentionally not committed to Git.

The bundle's `runtime.ini` identifies the schema as `CS1X_RUNTIME_BUNDLE_V3` and names `wave1.bin`, `samples.psv` and `voices.psv`. The Wave image is 4,194,304 bytes, CRC32 `0x4261C0BC`, SHA-1 `5286b933976f9e3a9ca82523b8d591b616cf9479`. This exactly matches the assembled 4-MiB QS300 Wave ROM from the audited `qs300.zip`.

Inventory of the supplied catalog:
- 1,481 sample records: 619 PCM12, 571 compressed8 and 291 PCM8.
- 12,167 voice key/velocity zones.
- 2,213 active elements and 1,088 selectors.
- Selector namespace is experimental: bank MSB 127; bank LSB is a zero-based RuntimeBundle bank index. It is not a Yamaha factory MIDI bank map.

## Structural audit results

A direct local audit of the supplied files found:
- all 1,481 sample records have valid in-range byte spans and a `format` label consistent with the format bits in `formatControl`;
- every sample's `dataAddress` matches the SWP00 loop-anchor / pre-loop addressing equation for its declared PCM format;
- all 12,167 voice zones have valid selector, key, velocity, root-pitch and element bounds;
- all 16 AWM2 register bytes in every zone are within 0–255;
- all voice zones resolve to a sample ID present in `samples.psv`, and all 1,481 sample IDs are referenced;
- the maximum number of simultaneously matching zones for an exact selector/key/velocity is four.

This is a structural and catalog-consistency check. It does not prove that the provisional zone register profile or tuning produces the intended factory QS300 sound.

## Validation boundary

The ROM file identity and RuntimeBundle inventory have been checked. The C++ loader validates the fixed 4-MiB Wave ROM size/CRC, sample record address/format rules, and voice-zone references/register bytes when it loads the directory.

The catalog is community/reference-derived. It must not be described as a factory QS300 preset bank. The schema name in `runtime.ini` is a CS1x RuntimeBundle version, so compatibility of the file layout does not make its bank/program selector namespace native QS300 firmware data.

No non-zero WAV render from this exact private bundle has yet been confirmed in the target Intel Mac session. That end-to-end render remains the next acceptance test.

## Intel Mac render check

The latest Intel artifact includes `qs300_render_probe`. After extracting the supplied RuntimeBundle on the Mac, run:

```sh
./qs300_render_probe "/path/to/QS300 Experimental RuntimeBundle" 127 0 1 60 100 /tmp/qs300-program-001-c4.wav
```

This selector has two matching zones in the supplied catalog for key 60 / velocity 100. Program 2 has three matching zones for the same key/velocity and can be tested with the program argument changed to `2`.

A passing probe must report:
- a non-zero number of started AWM2 elements;
- non-zero peak and RMS;
- `SWP00 stream fault channels: 0x0`;
- a valid 44.1 kHz stereo WAV output.

A passing probe would validate this experimental dry sample path only. Pitch accuracy, factory voice setup, MEG wet effects and hardware equivalence still require separate evidence.
