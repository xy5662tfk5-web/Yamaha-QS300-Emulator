# QS300 ROM provenance and fingerprints

These values were recorded in the supplied QS300 MAME full-ROM audit, checked against the QS300 MAME driver declarations, and re-verified against the user's supplied `qs300.zip`. They identify a dump; they do not authorize redistribution.

| Region / member | Size | CRC32 | SHA-1 |
|---|---:|---|---|
| Main CPU region (assembled after per-chip WORD_SWAP) | 2,097,152 | `938E8F14` | `094f1a606ac2394a81e07b6cbbc187a997ee1081` |
| `xq055e0.ic04` | 1,048,576 | `ABDBCC1F` | `998c3cd5b14d407cb0e1fcdea9a9f585cf73fe5a` |
| `xq320e0.ic24` | 1,048,576 | `5FE1A151` | `7e06716795fdd24e33a922a1f3fe77e6082b2abb` |
| SubCPU ROM `xq056e0.ic09` | 524,288 | `FF0ED0F9` | `be80b5e7c701db708e435c2c825d562cf20a284e` |
| SubCPU region (after WORD_SWAP) | 524,288 | `9E719C4F` | `08fbeee6ae9e9e5233ace8240ea9bf461972960b` |
| SWP00 Wave ROM `xq057c0.ic10` | 2,097,152 | `D4ADBC7E` | `32f653c7644d060f5a6d63a435ae3a7412386d92` |
| SWP00 Wave ROM `xq058c0.ic11` | 2,097,152 | `7B68F475` | `adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de` |
| SWP00 Wave ROM region (sequential concatenation) | 4,194,304 | `4261C0BC` | `5286b933976f9e3a9ca82523b8d591b616cf9479` |
| LCD CGROM `t6963c_0101.bin` | 1,024 | `547D118B` | `0dd3e3acd3d47e6ece644c98c390fc86587373e9` |

The SWP00 ROM assembly is sequential: `xq057c0.ic10` at offset `0x000000`, then `xq058c0.ic11` at offset `0x200000`. It is not byte-interleaved. The CPU byte swap is applied independently to each H8 chip, matching MAME's `ROM_LOAD16_WORD_SWAP`.

The supplied archive passed all five required ROM checks and the optional LCD ROM check. The assembled Main CPU region and Wave ROM also match their recorded region fingerprints. See [the firmware analysis](qs300-firmware-analysis.md) and run `python3 tools/qs300_firmware_audit.py /path/to/qs300.zip` to reproduce the audit.

## Reference RuntimeBundle contents (private input)

The reference bundle prepared from the supplied `qs300.zip` and `qs300Voices.zip` contains a 4-MiB Wave ROM, 1,481 sample records, 1,088 community voice selectors, 2,213 active element groups, and 12,167 note/velocity zones. Structural audits report no missing sample references and no sample spans outside the 4-MiB image.

Important limitations:

- The voice database is a community QS300 voice collection, not proof of the full factory bank.
- Root-pitch and the common 16-register voice-control profile were explicitly marked provisional in the reference bundle.
- The extracted 1,201-entry cents-to-mantissa pitch lookup table is verified against the QS300 SubCPU ROM; the complete H8 tuning accumulation and exponent/mode behavior remain incomplete.
- The raw Main CPU and SubCPU firmware images are now available in the supplied archive and checksum-verified. Keep them outside this repository.
- The MAME QS300 driver status is preliminary / machine not working.

Keep the reference RuntimeBundle outside this repository and run `qs300_inspect` against it.
