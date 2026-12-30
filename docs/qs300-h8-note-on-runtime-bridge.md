# QS300 H8 Note On runtime bridge

This document describes the host-side bridge from a captured H8 mailbox frame
and a captured SubCPU RAM image to the SWP00 note-effect pipeline. It does not
claim that the SubCPU CPU itself is emulated.

## Internal MIDI packet

`Swp00H8MidiPacketParser` validates the normalized SubCPU ROM before
parsing frames. The H8 parser consumes a channel-voice MIDI event first and a
separate routing trailer after it. The fixed event byte counts come from the
verified table at ROM `0x2F844`:

```
03 03 03 03 02 02 03 00
```

The table counts bytes including the status byte. The internal packet size is
that count plus one trailer byte. For example:

| Packet | MIDI bytes | Trailer | Total |
|---|---:|---:|---:|
| `B8 04 01 02` (CC) | 3 | `02` | 4 |
| `C8 25 02` (Program Change) | 2 | `02` | 3 |
| `98 3C 64 02` (Note On) | 3 | `02` | 4 |

System messages and variable-length SysEx frames are rejected; no running status
is inferred. The parser then calls the firmware-verified
`Swp00PartStateSlotMap` to resolve the actual slot and address using
status plus trailer. For `98`/`02`, the slot is 24 and the state
record begins at `0x60E0AE`.

## Required RAM capture

`Swp00H8RuntimeRamSnapshot` accepts caller-supplied raw bytes with an
explicit 24-bit base address. It copies those bytes and never manufactures
RAM contents from ROM or from a Factory Voice.

The capture must contain the complete 32-record PartState region:

- Base `0x60C5AE`
- Stride `0x120`
- Total `0x2400` bytes

The selected record's pointer at `PartState + 0xC2` selects one of four
per-key object blocks beginning at `0x60E9BE`. Each block is `0x500`
bytes with an object-record stride of `0x10`. The capture routine copies
the entire 80-record block and rejects partial blocks or unaligned object
pointers.

## Event fields read from RAM

The context builder uses the parsed packet's MIDI status and trailer, and reads
the following values from the captured address space:

| Input | Address |
|---|---:|
| Global mode | `0x60FDC0` |
| Alternate key | `0x611562` |
| Normalized MIDI key | `0x611564` |
| Multipart Part Detune | selected PartState +`0x09/+0x0A` (two bytes) |
| Velocity | `0x611565` (the capture stage determines whether H8 has already normalized it) |
| Global send mode | `0x611C42` |
| Global mode selector | `0x611C43` |
| H8 state flags | `0x600372`, `0x600373` |
| Variation correction | `ER3 + 0x41` |
| Expanded-object flag | `ER3 + 0x4A` |

The ER3 base is an explicit input from the caller's captured CPU context. It is
not guessed from a MIDI channel. The note-key and velocity values at `0x611564`
and `0x611565` are not substituted with the raw MIDI bytes; they are read
from the captured H8 RAM independently. The selected PartState bytes +0x09
and +0x0A are the two-byte Multipart Detune value (Yamaha's documented
default is 08 00).

## PartState velocity normalization

The firmware routine at SubCPU ROM `0x06468..0x064B2` normalizes the byte at
RAM `0x611565` before later note processing. It loads the selected PartState
pointer from `0x611558`, reads velocity depth at `+0x0C` and offset at
`+0x0D`, then executes an unsigned byte multiply, two 16-bit left shifts,
and takes the high byte. The offset is biased by `0x40), shifted left once,
and added. The result is clamped to `1..127` and written back to
`0x611565`.

The exact integer operation is:

```
scaled   = (velocity * depth) >> 6
adjusted = clamp(scaled + 2 * (offset - 0x40), 1, 127)
```

`Swp00H8NoteRecordResolver::adjust_velocity()` mirrors this fixed-point
operation. The producer-side H8 pipeline now carries that adjusted byte in the
precalculated Note On context. The JUCE callback passes it to
`Swp00H8NoteOnRouter::note_on_precalculated()`, which uses it for the renderer
only when the matching captured event resolved a real note-map record. The
correction remains producer-side; the audio callback does not read PartState or
run H8 arithmetic. Ordinary MIDI without a verified matching capture keeps
the raw host velocity.

This is **PartState-level input velocity scaling**. The RAM capture may
have been taken before or after H8 routine `0x06468`; therefore the prepared
candidate is forwarded to the renderer only when the capture manifest
explicitly declares `velocity_stage=pre_normalization`. With
`post_normalization`, `unknown`, or no key, the renderer keeps the captured
velocity and does not apply the transform a second time. The adjusted byte is
still exposed by the offline resolver for audit, but it is not silently used
as the live Note On velocity without that stage provenance.

This does not yet implement Factory Voice Common velocity depth/offset,
Element velocity curves, or the per-element AEG/FEG response that converts
velocity to audible level. Those remain separate sound-engine work.

## Audio-thread boundary

`QS300Processor::queueH8MailboxNotePacket` performs packet parsing,
RAM extraction, PartState import and `Swp00H8EffectRuntime::process_note`
on the producer side. It also mirrors the primary H8 Part Detune path at
0x0BA0A: the selected PartState's +0x09/+0x0A bytes are packed with the exact
H8 sign-extension arithmetic, then converted through the audited
key-dependent coefficient tables using the captured normalized key and global
mode. The resulting integer-cent correction is queued alongside the four
attenuation bytes, matching MIDI key/channel/velocity and fallback reason.

The JUCE audio callback consumes that completed result through
`Swp00H8NoteOnRouter::note_on_precalculated`. It does not run the H8
pipeline, allocate diagnostic strings, copy PartState or perform ROM table
lookups. The renderer adds the precomputed Part Detune cents to the note's
base pitch so later pitch-bend updates retain it. If the effect-send branch is
unavailable but the captured Part Detune calculation is valid, the pitch
correction still applies while effect sends fall back. If packet/RAM/PartState
data is absent or invalid, ordinary MIDI playback remains the fallback.

## What this bridge does not supply

The ROM contains the packet parser and the routing transform, but this project
does not yet run the original H8 SubCPU instruction stream as a complete CPU.
Therefore the bridge still requires an actual RAM capture and the corresponding
internal mailbox frame (or a trusted emulator/debugger that supplies them).
The current public MIDI input alone does not contain the trailer, the 32-slot
PartState image, the per-key object pool, or the ER3/register context. No
mapping from normal MIDI channel to those hidden H8 values is invented here.

## JUCE capture package

The plugin panel menu also accepts a folder containing exactly these inputs:

```text
h8-capture/
  h8_capture.txt
  packet.bin
  ram.bin
```

The manifest must contain the two explicit 24-bit address origins:

```ini
ram_base=0x600000
er3_base=0x600100
velocity_stage=pre_normalization
```

Use the actual base values from the capture; the numbers above are examples,
not universal defaults. The optional `velocity_stage` key accepts
`pre_normalization`, `post_normalization`, or `unknown`. Omit it (or use
`unknown`) unless the capture point is known: set `pre_normalization` only
when RAM byte `0x611565` was captured before H8 executes `0x06468`.
The default is conservative and never re-applies PartState scaling. `packet.bin` must be one complete channel-voice H8
internal frame including the extra routing trailer. `ram.bin` must be the raw
address-space byte image covering all required PartState, event-register and
per-key object locations.

In the JUCE panel's right-click menu choose **Queue one captured H8 Note On
package...** after the QS300 firmware ROM folder is loaded. Then play exactly
the same host MIDI channel, note number and velocity carried by the packet.
The queue is one-shot: it pairs the next matching Note On with the prepared H8
the precomputed Part Detune cents and any validated attenuation. A different
Note On consumes that queue slot but uses ordinary note playback. The menu item **Show H8 capture / last-route status** reports
the route reason code for the last Note On.

The capture is never inferred from the host MIDI event. If the packet, RAM
image, PartState pointer, or ER3 context is invalid, package loading is
rejected before the note context enters the audio queue.

## Offline capture probe

After building the core tools, a captured event can be checked without opening
the AU:

```sh
build/qs300_h8_note_event_probe /path/to/qs300-roms /path/to/internal-h8-packet.bin /path/to/h8-ram.bin 0x600000 0xER3BASE
```

Replace `0xER3BASE` with the actual 24-bit ER3 base captured from the H8 CPU
context. The probe prints the selected PartState, primary/secondary record
addresses, send bytes, dry branch and final attenuation register values. It
does not generate audio or alter the RAM image.

The new parser, RAM snapshot builder and queue are an explicit integration
boundary for the eventual H8 execution/capture source, not a claim that ordinary
host MIDI already activates the internal H8 path.
