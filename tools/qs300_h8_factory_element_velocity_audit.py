#!/usr/bin/env python3
"""Audit H8 factory-Element PEG/FEG and velocity-curve code windows.

This read-only audit fingerprints the QS300 SubCPU image, verifies the
Element-builder call sites, and checks ROM instructions that consume the
factory Element velocity-sensitivity fields. It does not claim that the
intermediate H8 work fields have all been mapped to SWP00 channel registers.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import zipfile
import zlib
from pathlib import Path

ROM_NAME = "xq056e0.ic09"
ROM_SIZE = 0x80000
ROM_CRC32 = "ff0ed0f9"
ROM_SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"
NORMALIZED_SHA256 = "3db13b212eb1dc412343ed350a4fdec7af0c5661b7ef000bddff6c3feb7753bf"

# (label, start, end, expected SHA-1)
CODE_WINDOWS = [
    ("factory Element setup and PEG calls", 0x0537C, 0x054C6,
     "fdc43b586a1008a5f0da6761108a7207efe02c0d"),
    ("PEG key/rate/level sensitivity", 0x055B2, 0x0563C,
     "5a86b77b0c0f8e87ee248940f4e5974be9cce886"),
    ("PEG velocity level sensitivity", 0x05694, 0x056DE,
     "d7c1b262c141ef4673de1762c6f016235103791c"),
    ("FEG velocity rate sensitivity", 0x058F2, 0x05934,
     "b7d699650555f04faaadcc40450e62818f5e6dea"),
    ("FEG velocity level sensitivity", 0x059F2, 0x05AD4,
     "d2f6133899ad51447b209b02b4b060c3c3dfb9de"),
    ("velocity curve and filter velocity sensitivity", 0x05CF0, 0x05E16,
     "ddc4a7c18f5975fe72eca7ecccc94119e285806b"),
    ("PartState/expanded-object velocity normalization", 0x05FC0, 0x06028,
     "b4a9322f2f852d54e5680eec3acc1c8bc913ed2a"),
    ("PartState velocity normalization", 0x06468, 0x064B8,
     "764fc0386c86426c2a3d575299ecf6704d360928"),
]

# Direct H8 BSR rel16 calls from the factory Element setup block.
CALLS = [
    (0x053E8, bytes.fromhex("5c 00 01 c6"), 0x055B2, "PEG rate key scaling"),
    (0x053F0, bytes.fromhex("5c 00 02 04"), 0x055F8, "PEG velocity rate sensitivity"),
    (0x053F8, bytes.fromhex("5c 00 02 98"), 0x05694, "PEG velocity level sensitivity"),
]

# Exact byte anchors. Explanations describe only what the instructions prove.
ANCHORS = [
    (0x055C0, "6e 68 00 16", "reads Element +0x16 (PEG rate scaling)"),
    (0x055D0, "6e 69 00 17", "reads Element +0x17 (PEG scaling center)"),
    (0x055D8, "6a 29 00 61 15 64", "uses normalized MIDI key at RAM 0x611564"),
    (0x055E8, "6e c9 00 56", "stores a derived byte at runtime Element +0x56"),
    (0x055FE, "6e 18 00 15", "reads Element +0x15 (PEG rate velocity sensitivity)"),
    (0x05612, "6a 29 00 61 15 65", "uses velocity at RAM 0x611565"),
    (0x05632, "6e d0 00 57", "stores a derived byte at runtime Element +0x57"),
    (0x0569A, "6e 18 00 14", "reads Element +0x14 (PEG depth velocity sensitivity)"),
    (0x056AE, "6a 29 00 61 15 65", "uses velocity at RAM 0x611565"),
    (0x056D4, "6e d0 00 58", "stores a derived byte at runtime Element +0x58"),
    (0x058F4, "6e 18 00 2d", "reads Element +0x2D (FEG rate velocity sensitivity)"),
    (0x05908, "6a 29 00 61 15 65", "uses velocity at RAM 0x611565"),
    (0x05926, "6e d0 00 5b", "stores a derived byte at runtime Element +0x5B"),
    (0x05A0A, "6e 69 00 06", "selects a path using Element +0x06"),
    (0x05A1E, "6e 69 00 2c", "reads Element +0x2C (FEG depth velocity sensitivity)"),
    (0x05AC2, "6e ae 00 2e", "stores a derived word at the output object +0x2E"),
    (0x05D72, "6a 2d 00 61 15 65", "loads normalized velocity from RAM 0x611565"),
    (0x05D8A, "6e 38 00 22", "reads Element +0x22 (filter velocity sensitivity)"),
    (0x05DB2, "6e 35 00 42", "reads Element +0x42 (velocity curve selector)"),
    (0x05DD2, "6e ed 00 51", "stores a derived byte at runtime Element +0x51"),
    (0x05FCE, "6e 68 00 e3", "tests selected PartState +0xE3"),
    (0x05FD6, "01 00 6b 21 00 60 fd ae", "loads expanded object pointer 0x60FDAE"),
    (0x05FDE, "6e 18 00 0d", "expanded object velocity depth at +0x0D"),
    (0x05FE2, "6e 19 00 0e", "expanded object velocity offset at +0x0E"),
    (0x05FEA, "6e 68 00 0c", "ordinary PartState velocity depth at +0x0C"),
    (0x05FF2, "6a 2d 00 61 15 65", "loads velocity from RAM 0x611565"),
    (0x06022, "6a ad 00 61 15 65", "writes normalized velocity to RAM 0x611565"),
    (0x06482, "6e 69 00 0c", "PartState velocity depth at +0x0C"),
    (0x06490, "6e 69 00 0d", "PartState velocity offset at +0x0D"),
    (0x064B2, "6a a8 00 61 15 65", "writes normalized velocity to RAM 0x611565"),
]


def read_member(source: Path) -> bytes:
    if source.is_dir():
        path = source / ROM_NAME
        if not path.is_file():
            raise FileNotFoundError(f"Missing SubCPU ROM: {path}")
        return path.read_bytes()
    if not zipfile.is_zipfile(source):
        raise ValueError("Input must be a ZIP archive or extracted ROM directory")
    with zipfile.ZipFile(source) as archive:
        matches = [name for name in archive.namelist()
                   if Path(name).name.lower() == ROM_NAME.lower()]
        if len(matches) != 1:
            raise FileNotFoundError(
                f"Expected exactly one {ROM_NAME} in archive, found {len(matches)}")
        return archive.read(matches[0])


def normalize_h8_words(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM has odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def audit(source: Path) -> dict:
    errors: list[str] = []
    raw = read_member(source)
    raw_crc = f"{zlib.crc32(raw) & 0xffffffff:08x}"
    raw_sha1 = hashlib.sha1(raw).hexdigest()
    raw_ok = (len(raw) == ROM_SIZE and raw_crc == ROM_CRC32
              and raw_sha1 == ROM_SHA1)
    if not raw_ok:
        errors.append("Raw SubCPU ROM does not match the audited QS300 chip fingerprint")

    rom = normalize_h8_words(raw)
    normalized_sha256 = hashlib.sha256(rom).hexdigest()
    normalized_ok = normalized_sha256 == NORMALIZED_SHA256
    if not normalized_ok:
        errors.append("Normalized SubCPU ROM SHA-256 mismatch")

    windows = []
    for label, start, end, expected in CODE_WINDOWS:
        code = rom[start:end]
        actual = hashlib.sha1(code).hexdigest()
        ok = len(code) == end - start and actual == expected
        if not ok:
            errors.append(f"Code-window hash/length mismatch: {label}")
        windows.append({
            "label": label, "range": f"0x{start:05X}..0x{end:05X}",
            "length_bytes": len(code), "sha1": actual, "matches": ok,
        })

    calls = []
    for pc, expected_bytes, expected_target, label in CALLS:
        actual = rom[pc:pc + 4]
        displacement = int.from_bytes(actual[2:4], "big", signed=True) if len(actual) == 4 else 0
        target = pc + 4 + displacement
        ok = actual == expected_bytes and target == expected_target
        if not ok:
            errors.append(f"Factory Element setup call mismatch at 0x{pc:05X}")
        calls.append({
            "pc": f"0x{pc:05X}", "target": f"0x{target:05X}",
            "expected_target": f"0x{expected_target:05X}",
            "operation": label, "bytes": actual.hex(" "), "matches": ok,
        })

    anchors = []
    for pc, encoded, description in ANCHORS:
        expected = bytes.fromhex(encoded)
        actual = rom[pc:pc + len(expected)]
        ok = actual == expected
        if not ok:
            errors.append(f"Instruction anchor mismatch at 0x{pc:05X}: {description}")
        anchors.append({
            "pc": f"0x{pc:05X}", "bytes": actual.hex(" "),
            "description": description, "matches": ok,
        })

    return {
        "ok": not errors,
        "rom": {
            "file": ROM_NAME, "size_bytes": len(raw), "crc32": raw_crc,
            "sha1": raw_sha1, "matches_mame": raw_ok,
            "normalized_sha256": normalized_sha256,
            "normalized_matches": normalized_ok,
        },
        "factory_element_builder_calls": calls,
        "code_windows": windows,
        "instruction_anchors": anchors,
        "verified_scope": [
            "The factory Element setup block calls the PEG key-scaling routine and two PEG velocity-sensitivity routines.",
            "The listed PEG/FEG routines read the corresponding factory Element bytes and normalized H8 velocity/key RAM.",
            "The listed routines write intermediate runtime-Element/output-object fields; these fields are not yet equated with final SWP00 register bytes.",
            "The 0x05FC0 normalizer chooses either PartState +0x0C/+0x0D or, when PartState +0xE3 is 1, the expanded object at 0x60FDAE +0x0D/+0x0E.",
        ],
        "evidence_boundary": (
            "The audit verifies ROM bytes, call targets and intermediate write locations. "
            "It does not establish the full dynamic-object lifetime, every velocity curve's "
            "table semantics, or the final conversion from these intermediate fields to "
            "the 16-byte SWP00 AWM2 register image."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path,
                        help="qs300.zip or a directory containing xq056e0.ic09")
    args = parser.parse_args()
    try:
        result = audit(args.rom_source)
    except Exception as exc:
        result = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(result, indent=2))
    return 0 if result.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
