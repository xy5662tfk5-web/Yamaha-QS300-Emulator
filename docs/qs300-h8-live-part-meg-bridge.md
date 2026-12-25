# QS300 live H8 PartState to MEG bridge

## Raw RAM capture format

The JUCE plug-in accepts a **raw, headerless 0x12000-byte dump** of H8
external RAM addresses `0x600000..0x611FFF`, inclusive. The capture is
not a ROM image and is not a RuntimeBundle.

The parser uses these verified addresses:

| H8 address | Meaning |
|---:|---|
| `0x60C5AE` | Base of 32 PartState records |
| `0x120` | PartState record stride; 32 records |
| `0x611F03` | Last packet routing-tag byte |
| `0x60FDBA` | Global selector |
| `0x60FDC4` | Global selector gate |
| `0x611C42` | Global send mode |
| `0x611C43` | Global mode selector |
| `0x600344` | Part-MEG update busy guard |
| `0x600352` | Chorus-mode source |
| `0x6002A3` | Chorus-state source |

The PartState array occupies `32 * 0x120 = 0x2400` bytes beginning at
`0x60C5AE`. If the selected record has `PartState+0x07 == 0`, the
big-endian pointer at `PartState+0xBE` must reference a complete 0x20-byte
Voice Descriptor inside the captured RAM window. A missing or out-of-range
descriptor is rejected; the parser does not synthesize one.

## JUCE integration

After firmware ROM validation, use the panel popup action
**Load H8 RAM snapshot (32 PartState slots)...** and choose the raw dump.
The plug-in validates its exact byte length, loads the firmware-backed
`Swp00H8EffectRuntime`, imports all 32 PartState records, validates the
Part-MEG effect lookup tables, and publishes the runtime session to the
audio callback.

Immediately before each incoming MIDI Note On, the callback:

1. Reads the exact MIDI status byte from the JUCE message.
2. Reads the captured routing tag from `0x611F03`; it does not infer this
   byte from the MIDI channel.
3. Uses the firmware-validated slot permutation to choose one of 32 records.
4. Builds selector inputs from the selected record plus the captured global
   H8 RAM fields and, where required, its referenced Voice Descriptor.
5. Runs the renderer's `Swp00H8EffectRuntime` overload. H8 side effects at
   `+0x102` and `+0x11E` are persisted back into the runtime's selected
   PartState record.
6. Commits the six coefficients to the active `Swp00MegRegisterFile` and
   calls `Swp00MegProcessor::update_registers()` without resetting delay
   RAM, LFO phases, or filter histories. The note is then started and enters
   the ordinary seven-bus AWM2 -> MEG render path.

Runtime session objects are retained after publication so the audio thread
never observes a freed session when a replacement snapshot is loaded.

## Important routing limitation

The RAM dump contains the **last observed** packet trailer at `0x611F03`.
A raw JUCE MIDI event has no extra H8 trailer byte. Therefore this bridge
uses the imported tag as the active source tag until a new RAM capture is
loaded. It is not proof that every future host event carries the same
trailer. A full live MainCPU/SubCPU packet adapter must eventually transport
the trailer alongside each MIDI event and update it per packet. The current
code deliberately does not substitute `MIDI channel` for that byte.

Likewise, this stage refreshes the active Part-MEG image before Note On
using the imported PartState snapshot. It does not yet emulate every H8
parameter-command packet that can mutate PartState between captures. Those
commands require their own verified MIDI packet decoder/dispatcher and
must update the runtime bank before the next audio event.

## Regression coverage

`qs300_h8_runtime_ram_snapshot_test` verifies:

- exact raw capture length and the 32-record array extraction;
- exact routing-tag and global H8 RAM field extraction;
- MIDI status + captured tag resolution through the ROM slot map;
- Voice Descriptor pointer validation for the `+0x07 == 0` path;
- rejection of a descriptor pointer outside the captured H8 RAM window.

`qs300_reference_voice_part_meg_bridge_test` verifies the live renderer
bridge, six register writes, persistence of H8 side effects, preservation
of neighboring PartState records, and the busy-guard no-write path.
