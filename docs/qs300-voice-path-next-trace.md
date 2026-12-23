# QS300 voice-to-SWP00 path: next trace

Date: 2026-12-22

## Objective

Recover the normal-playback path that converts a selected QS300 voice, key and velocity into the per-channel SWP00 register image. Do not use the channel-0 diagnostic tone as a substitute for this path, and do not label the community/reference zone catalog as a factory voice bank.

## Confirmed downstream chain

The following evidence is already independently fingerprinted against the supplied QS300 SubCPU ROM:

1. The pitch routine at normalized SubCPU ROM 0x09B14 reads the 1,201-word mantissa table at 0x2D99A. Two callers at 0x0996A and 0x0B388 store its 16-bit result at RAM 0x611FC0.
2. The parameter-transfer block at 0x097B8..0x09911 reads a 28-byte RAM shadow at 0x611FA8..0x611FC3 and writes selected bytes to a computed SWP00 channel window.
3. The verified transfer block contains 21 direct byte copies and three transformed groups. Its observed output offsets include:
   - 0x0140..0x0141: sample start / pre-loop position
   - 0x0400..0x0441: filter and LFO control
   - 0x0480..0x0481: additional LFO modulation
   - 0x04C0..0x04C1: attack envelope (converted)
   - 0x0500..0x0501: decay envelope
   - 0x0540..0x0541: reverb and dry send
   - 0x0580..0x0581: chorus and variation send
   - 0x05C0..0x05C1: level and pan
   - 0x0600..0x0601: sample format/control and address high
   - 0x0640..0x0641: sample address middle and low
   - 0x0680..0x0681: pitch word
   - 0x06C0..0x06C1: loop count
4. The parameter-transfer block establishes a downstream RAM-shadow-to-SWP00 path, but its entry reachability and the calculation of the channel base in ER0 are not established.

## Upstream candidates

The current RAM-shadow audit fingerprints two candidate code windows:

- 0x0B220..0x0B26B: loads byte fields through ER6+0x13/0x14 and word fields through ER7+0x16/0x18/0x1A, then stores selected fields into the RAM shadow.
- 0x0B8E8..0x0B93F: copies R6 low/high and fields through ER6+0x07..0x0C into the RAM shadow.

The aligned direct-call and 32-bit-pointer scans do not find direct references to either window start. This is not proof that the routines are unreachable: they may be entered indirectly, through a containing function, or at an interior address. The source structures have not been identified as factory voice/element records.

## H8 map-page selector input traced (2026-12-23)

The dynamic page selector is now connected to a concrete caller and its input fields:

- The routine at `0x06916` is called by the relative `BSR.W` at `0x06F8E`.
- The caller supplies a 16-bit pair: `R0H = R2L` and `R0L = [ER6+3]`.
- The upstream setup at `0x06E2A` copies the routine's incoming `R0L` to `R2L); at `0x06E2C`, `ER6` is loaded from RAM pointer `0x611558`.
- Inside the selector, `R5H` indexes a state record at `0x60C5AE + R5H*0x120`; `R5L` is the table index from `[ER6+3]`.
- Global mode byte `0x60FDC0` selects the table path. Mode 1 uses A if state-record byte +1 is `0x7F`, B if byte +2 is zero, or the fixed page-20 default otherwise. All other modes use the primary selector table `0x39A02`.
- The selected byte is a direct map-page number, stored at `0x61165A`; the page base is `0x3E048 + selector*0x100`, stored at `0x61165C`.

This closes the H8-level provenance of the table index, not its semantic identity. The byte at `[0x611558]+3` and the routine parameter have not been proven to be a Program, Voice, Element, or MIDI-note value. This selector index is distinct from the later note-index byte `[ER6+0x6F]` used to read one of 128 entries inside the chosen page.

## Required next reverse-engineering steps

1. Disassemble and classify every read/write of 0x611FA8..0x611FC3, preserving instruction boundaries and caller context rather than relying only on aligned opcode scans.
2. Trace the ER6 and ER7 provenance at both candidate windows backwards to the routine that selects the source structure.
3. Trace the source structure at RAM pointer `0x611558`, especially field `+3), and the input parameter passed to routine `0x06E26`; connect them to the factory Voice/Element and Program Change path without assuming that the field is a MIDI note.
4. Identify where key number and velocity select an element/zone, and record the exact source fields that become the shadow bytes.
5. Trace the writer's ER0 setup backwards to establish channel index, channel stride and any channel allocation decision.
6. Validate the recovered chain against an independent MAME execution trace or hardware capture before translating the result into production renderer code.

## Implementation gate

Do not add a guessed factory voice translator yet. Once the upstream field layout, units, and channel base are proven, implement a typed firmware-derived voice image and tests for:

- sample start, loop length, format and address reconstruction;
- pitch conversion and boundary cases;
- transformed attack/filter fields;
- key and velocity zone selection;
- exact SWP00 channel register writes.

Until then, keep the current community/reference renderer explicitly labelled experimental. The existing sample stream, AWM2 blocks and MEG processor remain useful downstream components, but they do not by themselves establish factory voice fidelity.

## Existing reproducible audits

- `python3 tools/qs300_h8_pitch_audit.py /path/to/qs300.zip`
- `python3 tools/qs300_h8_awm2_parameter_writer_audit.py /path/to/qs300.zip`
- `python3 tools/qs300_h8_parameter_shadow_audit.py /path/to/qs300.zip`
- `python3 tools/qs300_h8_dispatch_table_audit.py /path/to/qs300.zip`
