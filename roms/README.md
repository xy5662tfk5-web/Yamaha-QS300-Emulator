# Private ROM dumps

Place only ROM images you are authorized to use here. This directory is ignored by Git.

The QS300 MAME ROM set historically audited for this project contains:

- `xq055e0.ic04` — 1 MiB main CPU ROM
- `xq320e0.ic24` — 1 MiB main CPU ROM
- `xq056e0.ic09` — 512 KiB sound/control SubCPU ROM
- `xq057c0.ic10` — 2 MiB SWP00 Wave ROM, first half
- `xq058c0.ic11` — 2 MiB SWP00 Wave ROM, second half
- `t6963c_0101.bin` — 1 KiB LCD character generator ROM

Known MAME fingerprints are recorded in `docs/rom-provenance.md`. Validate every dump by size and hash before using it. Do not upload ROM bytes to this repository or include them in releases.
