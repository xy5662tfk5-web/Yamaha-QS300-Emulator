# QS300 factory Voice → Wave Number → AWM2 descriptor crosswalk

Date: 2026-12-23

## Result

The QS300 SubCPU ROM contains a direct Wave Number pointer directory and a 16-byte AWM2 descriptor table. Combining this directory with the 128 already-decoded factory Normal Voices resolves the exact descriptor key zone used by every factory Voice Element for each MIDI note.

This closes the **Wave Number + MIDI note → descriptor-zone selection** part of the factory sound path. It does not yet close the complete factory Voice → SWP00 register conversion or prove normal-playback call reachability.

## ROM lookup structures

Source chip: `xq056e0.ic09`, 512 KiB. MAME loads it with `ROM_LOAD16_WORD_SWAP`; the audit validates raw CRC32 `FF0ED0F9` and SHA-1 `be80b5e7c701db708e435c2c825d562cf20a284e`.

| Structure | Normalized SubCPU ROM offset | Size / count | Verified format |
|---|---:|---:|---|
| Wave Number pointer table | `0x43E98` | 247 × 2 bytes | Big-endian byte offsets relative to descriptor base |
| AWM2 descriptor table | `0x3F748` | 1,141 × 16 bytes | Fixed 16-byte records |

The pointer values are monotonic, 16-byte aligned and span exactly `0x0000..0x4750`. Each adjacent pair selects one non-empty group for Wave Numbers 0–245.

Every Wave Number group has a continuous key map from MIDI 0 through 127, no gaps/overlaps and exactly one final high-key sentinel `0xFF`. In the logical key map that sentinel means MIDI 127.

## Descriptor fields established

| Byte range | Interpretation |
|---|---|
| `0x00..0x03` | Retained raw; semantics not yet established |
| `0x04..0x05` | Big-endian samples-before-loop |
| `0x06..0x08` | Big-endian 24-bit loop sample count |
| `0x09..0x0B` | Big-endian 24-bit SWP00 loop-anchor address |
| `0x0C` | SWP00 format/control byte |
| `0x0D` | Retained raw; semantics not yet established |
| `0x0E` | MIDI key low |
| `0x0F` | MIDI key high; `0xFF` is the final-zone sentinel for 127 |

The 24-bit start/data address is derived from loop anchor, pre-loop sample count and format-control mode using the existing SWP00 address rules:

- PCM16: `loopAnchor - preLoopSamples × 2`
- packed PCM12: four-sample group/lane addressing (six encoded bytes per four samples)
- PCM8: `loopAnchor - preLoopSamples`
- compressed8: `loopAnchor` for zero pre-loop, otherwise `loopAnchor + 1 - preLoopSamples`

All 1,141 derived data addresses, loop anchors, pre-loop counts, loop counts and format controls match the independent descriptor-derived `qs300-samples.psv` reference catalogue (1,141/1,141).

## Factory Voice bank resolution

The 128 compact factory Normal Voice records contain 420 enabled Elements in total. Applying each Element's Wave Number and its note limits to the 246 Wave Number descriptor groups gives:

| Metric | Result |
|---|---:|
| Factory voices | 128 |
| Active factory Elements | 420 |
| Distinct Wave Numbers used by factory voices | 118 |
| ROM Wave Number groups | 246 |
| AWM2 descriptors | 1,141 |
| Factory Element × descriptor intersections | 2,222 |
| Missing Wave Number groups | 0 |
| Factory note-coverage gaps | 0 |
| Descriptor/sample-catalog cross-checks | 1,141 / 1,141 |

Intersection format counts (these are factory Element/descriptor intersections, not unique descriptors): PCM8 398, packed PCM12 1,048, compressed8 776.

52 of the 420 factory Elements have a non-zero Element Address Offset. Those values are preserved in the report as raw 14-bit fields and are **not applied** by the current resolver. Their transformation must be traced through the H8 firmware before final playback.

## CrystaLake: exact first-note selection map

Factory preset 1, CrystaLake, contains three enabled Elements, all with full MIDI key and velocity ranges. The Wave Number descriptor selection is now resolved:

### Element 1 — Wave Number 215 (Ow Digi 21)

| MIDI key | Descriptor | Format | Data address | Loop samples |
|---:|---:|---|---:|---:|
| 0–41 | 1002 | PCM8 | `0x3FBA0E` | 256 |
| 42–53 | 1003 | PCM8 | `0x3FBB12` | 128 |
| 54–77 | 1004 | PCM8 | `0x3FBB96` | 256 |
| 78–95 | 1005 | PCM8 | `0x3FBC9A` | 128 |
| 96–101 | 1006 | PCM8 | `0x3FBD1E` | 64 |
| 102–127 | 1007 | packed PCM12 | `0x07ED0A` | 441 |

### Elements 2 and 3 — Wave Number 227 (Lw Pad 2)

| MIDI key | Descriptor | Format | Data address | Loop samples |
|---:|---:|---|---:|---:|
| 0–80 | 1065 | compressed8 | `0x23B7DF` | 10,334 |
| 81–101 | 1066 | PCM8 | `0x36B716` | 13,281 |
| 102–108 | 1067 | PCM8 | `0x38FAA6` | 26,382 |
| 109–127 | 1068 | packed PCM12 | `0x07ED0A` | 441 |

This tells the engine exactly which descriptor/sample stream to choose at a MIDI note for CrystaLake. It does not yet determine the root pitch, pitch word, fine-tune path, H8 envelope/filter conversion or multi-element channel allocation.

## C++ implementation

- `include/qs300/swp00_wave_directory.hpp`
- `src/swp00_wave_directory.cpp`
- `tests/qs300_swp00_wave_directory_test.cpp`
- `tools/qs300_factory_voice_probe.cpp`

`Swp00WaveDirectory` verifies the pointer table, descriptor bounds, group continuity and all 246 full-key maps. Its `select(waveNumber, midiNote)` API returns the exact descriptor for that Wave Number and note.

The `qs300_factory_voice_probe` command-line tool loads the verified ROM set, reads a factory Voice and prints the descriptor selected for each active Element at a chosen MIDI note/velocity:

```sh
build/qs300_factory_voice_probe /path/to/qs300-roms 1 60 100
```

The tool prints the raw descriptor bytes and stream fields. It explicitly does not apply non-zero Address Offset, convert pitch or program the full SWP00 channel.

## Reproduce the complete crosswalk

```sh
python3 tools/qs300_factory_voice_awm2_crosswalk.py \
  /path/to/qs300.zip \
  /path/to/QS300-AWM2-SWP00-Reference-Data.zip \
  /path/to/qs300_factory_voice_audit.json \
  --output reports/qs300_factory_voice_awm2_crosswalk.json
```

The generated crosswalk retains all 128 voices and 420 active elements, including descriptor intersections, velocity ranges, raw Address Offset and per-zone SWP00 stream metadata. Raw ROM bytes are never copied into the generated report.

## Remaining sound-engine blockers

1. Decode the factory Element Address Offset field for the 52 non-zero cases and establish how it alters the sample selection/start address.
2. Trace the H8 pitch-conversion path from Element note shift/detune, key scaling, part tuning and the 1,201-entry cents-to-mantissa LUT into SWP00 pitch registers.
3. Trace the normal-playback caller that fills the RAM parameter shadow from a selected factory Voice/Element/key/velocity and invokes the verified sample-record-to-shadow block.
4. Convert AEG/FEG/PEG and velocity/level/pan fields into actual SWP00 register writes using firmware-derived transformations.
5. Render CrystaLake dry at several notes and compare with a physical QS300 or trusted hardware recording. Do not claim authentic factory playback until this comparison is done.
