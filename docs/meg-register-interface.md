# SWP00 MEG register interface

The QS300 SubCPU maps the SWP00 device at `0x200000–0x2007ff`. The MEG-related byte offsets inside that 0x800-byte window are:

| SWP00 byte offset | Meaning | Capacity |
|---:|---|---:|
| `0x004` | MEG control / variation select and mute flags | 1 byte |
| `0x180–0x1FF` | MEG delay-buffer offsets | 64 × 16-bit words |
| `0x200–0x37F` | MEG coefficients/constants | 192 × 16-bit words |

The two 16-bit register banks are byte addressed. An even address accesses the high byte and an odd address accesses the low byte. The stored word is preserved as written; the DSP's fixed-point helpers interpret only the low ten coefficient bits where appropriate.

`Swp00MegRegisterFile` models this byte interface. It provides checked byte reads/writes, word inspection helpers and reset behavior. It does **not** execute the MEG program, maintain delay lines, or produce effect audio.

The byte offsets and high/low ordering follow the MAME SWP00 reference implementation in `src/devices/sound/swp00.cpp`. The SubCPU's 16-bit writers include the constant-index writer at `0x027732`, offset-index writer at `0x027908`, global MEG control writer at `0x027F7A`, and profile dispatcher at `0x027FF2`.

See [QS300 MEG firmware maps](qs300-meg-firmware-maps.md) for the extracted register-index tables and the remaining boundary between static map data and runtime coefficient values.
