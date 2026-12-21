# Reference bundle validation report

Input: the user's previously supplied `Yamaha-QS300-MAME-SWP00-Reference-ROMs-Audited-MultiNote.zip`, extracted locally for inspection. ROM binaries and the private reference bundle are not included in this source project.

Command:

```sh
./build/qs300_inspect "/path/to/Yamaha-QS300-MAME-SWP00-Reference"
```

Observed output:

```text
QS300 reference bundle: structurally valid
Wave ROM: 4194304 bytes, CRC32 0x4261C0BC
Sample records: 1481
Voice zones: 12167
Unique voice selectors: 1088
Active voice elements: 2213
Referenced samples: 1481
Note: structural validation only; audio fidelity is not established.
```

Build verification in the current container:

- CMake configure: passed.
- C++17 compile: passed.
- CTest: 1/1 passed.
- Reference bundle inspection: passed.

This is a Linux bootstrap build, not an Intel macOS or plug-in build. The project still has no audible SWP00 renderer or AU/VST3/Standalone targets at this milestone.
