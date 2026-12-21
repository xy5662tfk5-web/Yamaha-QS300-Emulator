#!/usr/bin/env python3
"""Audit an authorized Yamaha QS300 MAME ROM set without modifying it.

The fingerprints and CPU byte-order transformation correspond to the QS300
machine definition in MAME. ROM bytes are read only; none are copied to output.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import zipfile
import zlib
from pathlib import Path
from typing import Dict, Tuple

EXPECTED: Dict[str, Tuple[int, str, str]] = {
    "xq055e0.ic04": (0x100000, "abdbcc1f", "998c3cd5b14d407cb0e1fcdea9a9f585cf73fe5a"),
    "xq320e0.ic24": (0x100000, "5fe1a151", "7e06716795fdd24e33a922a1f3fe77e6082b2abb"),
    "xq056e0.ic09": (0x080000, "ff0ed0f9", "be80b5e7c701db708e435c2c825d562cf20a284e"),
    "xq057c0.ic10": (0x200000, "d4adbc7e", "32f653c7644d060f5a6d63a435ae3a7412386d92"),
    "xq058c0.ic11": (0x200000, "7b68f475", "adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de"),
}
OPTIONAL = {
    "t6963c_0101.bin": (0x400, "547d118b", "0dd3e3acd3d47e6ece644c98c390fc86587373e9"),
}


def read_member(source: Path, member: str) -> bytes:
    if source.is_dir():
        path = source / member
        if not path.is_file():
            raise FileNotFoundError(f"Missing ROM member: {path}")
        return path.read_bytes()
    if zipfile.is_zipfile(source):
        with zipfile.ZipFile(source) as archive:
            matches = [n for n in archive.namelist() if Path(n).name.lower() == member.lower()]
            if len(matches) != 1:
                raise FileNotFoundError(f"Expected one {member} in archive, found {len(matches)}")
            return archive.read(matches[0])
    raise ValueError("Input must be a ROM directory or ZIP archive")


def word_swap(data: bytes) -> bytes:
    """Apply MAME ROM_LOAD16_WORD_SWAP to one CPU ROM chip."""
    if len(data) & 1:
        raise ValueError("16-bit word-swapped ROM has odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def fingerprint(data: bytes) -> dict:
    return {
        "size": len(data),
        "crc32": f"{zlib.crc32(data) & 0xffffffff:08x}",
        "sha1": hashlib.sha1(data).hexdigest(),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path, help="Directory or ZIP containing the QS300 ROM members")
    args = parser.parse_args()

    loaded: Dict[str, bytes] = {}
    report = {"roms": {}, "mame_region_checks": {}, "cpu_reset_vectors": {}, "ok": False}
    errors = []

    for name, (size, crc, sha1) in EXPECTED.items():
        try:
            data = read_member(args.rom_source, name)
        except Exception as exc:
            errors.append(str(exc))
            continue
        loaded[name] = data
        got = fingerprint(data)
        got["expected_crc32"] = crc
        got["expected_sha1"] = sha1
        got["matches_mame"] = len(data) == size and got["crc32"] == crc and got["sha1"] == sha1
        report["roms"][name] = got
        if not got["matches_mame"]:
            errors.append(f"Fingerprint mismatch: {name}")

    for name, (size, crc, sha1) in OPTIONAL.items():
        try:
            data = read_member(args.rom_source, name)
        except FileNotFoundError:
            continue
        got = fingerprint(data)
        got["expected_crc32"] = crc
        got["expected_sha1"] = sha1
        got["matches_mame"] = len(data) == size and got["crc32"] == crc and got["sha1"] == sha1
        report["roms"][name] = got
        if not got["matches_mame"]:
            errors.append(f"Fingerprint mismatch: {name}")

    if all(name in loaded for name in EXPECTED):
        # Swap each H8 chip independently before concatenating the CPU regions.
        main_region = word_swap(loaded["xq055e0.ic04"]) + word_swap(loaded["xq320e0.ic24"])
        sub_region = word_swap(loaded["xq056e0.ic09"])
        # The two SWP00 Wave ROM chips are loaded sequentially, without word swap.
        wave_region = loaded["xq057c0.ic10"] + loaded["xq058c0.ic11"]
        wave_crc = f"{zlib.crc32(wave_region) & 0xffffffff:08x}"
        report["mame_region_checks"] = {
            "maincpu_size": len(main_region),
            "maincpu_crc32": f"{zlib.crc32(main_region) & 0xffffffff:08x}",
            "maincpu_sha1": hashlib.sha1(main_region).hexdigest(),
            "subcpu_size": len(sub_region),
            "subcpu_crc32": f"{zlib.crc32(sub_region) & 0xffffffff:08x}",
            "subcpu_sha1": hashlib.sha1(sub_region).hexdigest(),
            "swp00_wave_size": len(wave_region),
            "swp00_wave_crc32": wave_crc,
            "swp00_wave_crc32_expected": "4261c0bc",
            "swp00_wave_crc32_matches": wave_crc == "4261c0bc",
            "cpu_word_swap": "16-bit byte swap independently per H8 chip (MAME ROM_LOAD16_WORD_SWAP)",
        }
        for label, region in (("maincpu", main_region), ("subcpu", sub_region)):
            reset = int.from_bytes(region[0:4], "big")
            report["cpu_reset_vectors"][label] = {
                "reset_vector_address": "0x000000",
                "entry_point": f"0x{reset:06x}",
                "first_instruction_bytes": region[reset:reset + 8].hex(" ") if reset + 8 <= len(region) else None,
                "entry_inside_region": reset + 2 <= len(region),
            }
            if reset + 2 > len(region):
                errors.append(f"{label} reset vector points outside region")
        if wave_crc != "4261c0bc":
            errors.append("Combined SWP00 Wave ROM CRC32 does not match 4261C0BC")

    report["ok"] = not errors and len(loaded) == len(EXPECTED)
    report["errors"] = errors
    print(json.dumps(report, indent=2))
    return 0 if report["ok"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
