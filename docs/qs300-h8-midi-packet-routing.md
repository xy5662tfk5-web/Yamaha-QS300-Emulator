# QS300 H8 MIDI packet framing and part-state routing trailer

Date: 2026-12-23

## Verified result

The extra byte read by the SubCPU at PC 0x249E is not part of the standard MIDI event. It is a packet trailer consumed after the MIDI event's status and data bytes. The SubCPU stores it at RAM 0x611F03 and uses it in the channel-to-part-state-slot transform.

The evidence spans both processors: MainCPU code constructs MIDI Control Change and Program Change packets with a final 0x02 byte, while the SubCPU chooses the number of MIDI bytes from the status class before consuming the extra byte.

## MainCPU packet producer examples

The following normalized MainCPU ROM code windows write a packet to RAM 0x6042C0, set its byte count, and call the byte sender at 0x00F61C. The four windows are independently fingerprinted by tools/qs300_h8_midi_packet_routing_audit.py.

| PC | Packet template | Byte count | MIDI interpretation |
|---:|---|---:|---|
| 0x003BB8 | B8 04 01 02 | 4 | Control Change, channel nibble 8, CC#4 value 1, trailer 02 |
| 0x003BE6 | B8 <dynamic-controller> 7F 02 | 4 | Control Change, channel nibble 8, dynamic controller number, value 127, trailer 02 |
| 0x003C14 | B8 20 <dynamic-value> 02 | 4 | Control Change, channel nibble 8, CC#32 (Bank Select LSB), dynamic value, trailer 02 |
| 0x003C42 | C8 <dynamic-program> 02 | 3 | Program Change, channel nibble 8, dynamic program number, trailer 02 |

The instruction sequence at 0x18DD is preserved as a dynamic/opaque value source where it appears; its exact data provenance is not assigned by this audit. The sender at 0x00F61C writes the requested number of bytes to the MainCPU-to-SubCPU mailbox. These windows prove packet construction patterns in ROM, but the full runtime reachability of the enclosing caller is not claimed.

## SubCPU packet parser

The SubCPU input queue is based at 0x611132, with read index 0x61112C. The verified read points are:

| PC | Destination | Parsed field |
|---:|---|---|
| 0x0241A | R0L | MIDI status |
| 0x02448 | R0H | first MIDI data byte |
| 0x02482 | R1L | optional second MIDI data byte |
| 0x0249E | R4L | packet trailer / routing tag |

Before reading the optional second data byte, the parser indexes the eight-byte length table at ROM 0x2F844 using (status >> 4) & 7. The table is:

    03 03 03 03 02 02 03 00

For the observed status classes:
- B8 (Control Change on MIDI channel 9; low nibble 8) selects length 3: status plus two data bytes.
- C8 (Program Change on MIDI channel 9; low nibble 8) selects length 2: status plus one data byte.

The parser therefore consumes the standard MIDI event bytes first. It then reads one additional byte at 0x249E, stores it at 0x611F03 at 0x24A6, and uses it in the slot-selection routine. This establishes the trailer position even though the MIDI messages have different lengths.

## Routing consequence verified in the firmware

The transform at 0x24A6..0x24F7 applies these rules:

| Trailer byte | Input index used for the forward table |
|---|---|
| 0x02 or 0x04 | MIDI status low nibble + 0x10 |
| 0x03 | fixed index 0x1F |
| any other value | MIDI status low nibble |

For the MainCPU examples above, status B8 or C8 has channel nibble 8 and trailer 0x02. That produces normalized index 24; the forward permutation at 0x38C88 maps it to internal slot 24. The corresponding state-record address is:

    0x60C5AE + 24 * 0x120 = 0x60E0AE

This is an internal state slot and address. It is not yet safe to equate it with a user-visible QS300 part number, MIDI channel label, sequencer track, or a particular Voice bank.

## Implementation and reproduction

The existing C++ Swp00PartStateSlotMap::resolve(midi_status, routing_tag, ...) already implements the verified transform; no guessed DSP behavior was added. The new audit checks:
- raw fingerprints for MainCPU and SubCPU ROM chips and the assembled MainCPU region;
- four MainCPU packet producer windows and seven SubCPU parser/signature windows;
- the MIDI length table and full routing transform instruction block;
- resulting slot/state-record address for the two demonstrated MIDI status classes.

Run:

    python3 tools/qs300_h8_midi_packet_routing_audit.py /path/to/qs300.zip

Default output is reports/qs300_h8_midi_packet_routing_audit.json. The audit is read-only and does not copy ROM bytes into the repository.

## Remaining uncertainty

- The four MainCPU code windows are verified, but the enclosing caller reachability has not been proven.
- The selected producer examples demonstrate trailer 0x02. Values 0x03 and 0x04 are verified in the SubCPU transform, but their MainCPU producer examples have not yet been traced.
- RAM byte 0x611F03 has additional consumers elsewhere in the SubCPU firmware. Its complete Yamaha-level semantics are not yet known.
- The trailer-to-slot route is understood at the machine-code level, but the link from that part-state record to factory Voice/Element selection and note-record page remains open.
