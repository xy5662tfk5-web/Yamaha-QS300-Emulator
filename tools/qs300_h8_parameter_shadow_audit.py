#!/usr/bin/env python3
"""Audit candidate QS300 SubCPU writes that populate the SWP00 RAM shadow.

Read-only ROM audit. It verifies two H8 code windows, inventories direct
MOV.B/MOV.W absolute accesses into 0x611FA8..0x611FC3, and checks for direct
BSR/JSR and aligned 32-bit-pointer references to the two candidate window
starts. Absence of direct references does not rule out indirect dispatch,
entry through a containing routine, or computed control flow.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import zipfile
import zlib
from collections import Counter, defaultdict
from pathlib import Path

ROM_NAME = "xq056e0.ic09"
ROM_SIZE = 0x80000
ROM_CRC32 = "ff0ed0f9"
ROM_SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"
NORMALIZED_SHA256 = "3db13b212eb1dc412343ed350a4fdec7af0c5661b7ef000bddff6c3feb7753bf"

RAM_START = 0x611FA8
RAM_END = 0x611FC4  # exclusive

CANDIDATE_WINDOWS = [
    {
        "name": "sample_metadata_candidate_A",
        "start": 0x0B220,
        "end": 0x0B26C,
        "sha1": "c4f8a2c4ce3fa24df27202a08b6dab477c9abe99",
        "description": (
            "Byte loads using ER6 plus displacements 0x13/0x14 and word loads "
            "using ER7 plus 0x16/0x18/0x1A are copied into selected RAM shadow fields."
        ),
    },
    {
        "name": "sample_metadata_candidate_B",
        "start": 0x0B8E8,
        "end": 0x0B940,
        "sha1": "7abd84823d2849587180f8aab49b83acedb706c4",
        "description": (
            "R6 low/high bytes and bytes read through ER6+0x07/0x08/0x0C/0x09/0x0A/0x0B "
            "are stored into RAM shadow fields."
        ),
    },
]

EXPECTED_INVENTORY = {
    "total": 146,
    "stores": 81,
    "loads": 65,
    "byte_stores": 74,
    "word_stores": 7,
    "byte_loads": 59,
    "word_loads": 6,
    "canonical_sha256": "9686aeb0119de18e64b38f26609e1ad8d3388c36b87c66ba8835354449a47b91",
}
DIRECT_TARGETS = (0x0B220, 0x0B8E8)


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
                f"Expected exactly one {ROM_NAME} in ZIP, found {len(matches)}")
        return archive.read(matches[0])


def fingerprint(data: bytes) -> dict:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xffffffff:08x}",
        "sha1": hashlib.sha1(data).hexdigest(),
    }


def normalize_h8_words(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM has odd byte length")
    result = bytearray(data)
    result[0::2], result[1::2] = data[1::2], data[0::2]
    return bytes(result)


def scan_shadow_accesses(rom: bytes) -> list[dict]:
    """Find aligned H8 MOV.B/MOV.W absolute reads and writes to the RAM range."""
    result = []
    for pc in range(0, len(rom) - 5, 2):
        first, second = rom[pc], rom[pc + 1]
        if first not in (0x6A, 0x6B):
            continue
        mode = second & 0xF0
        if mode not in (0x20, 0xA0):
            continue
        address = int.from_bytes(rom[pc + 2:pc + 6], "big")
        if not RAM_START <= address < RAM_END:
            continue
        width = "byte" if first == 0x6A else "word"
        operation = "store" if mode == 0xA0 else "load"
        result.append({
            "pc": pc,
            "address": address,
            "width": width,
            "operation": operation,
            "register_encoding": second & 0x0F,
            "bytes": rom[pc:pc + 6].hex(" "),
        })
    return result


def scan_direct_calls(rom: bytes, target: int) -> list[dict]:
    """Aligned byte-pattern scan for H8 BSR rel8/rel16 and JSR abs24."""
    found = []
    for pc in range(0, len(rom) - 3, 2):
        op = int.from_bytes(rom[pc:pc + 2], "big")
        if op & 0xFF00 == 0x5500:
            displacement = op & 0xFF
            if displacement & 0x80:
                displacement -= 0x100
            decoded = (pc + 2 + displacement) & 0xFFFFFF
            if decoded == target:
                found.append({"pc": f"0x{pc:05X}", "kind": "BSR rel8"})
        elif op == 0x5C00:
            displacement = int.from_bytes(rom[pc + 2:pc + 4], "big", signed=True)
            decoded = (pc + 4 + displacement) & 0xFFFFFF
            if decoded == target:
                found.append({"pc": f"0x{pc:05X}", "kind": "BSR rel16"})
        elif op & 0xFF00 == 0x5E00:
            decoded = ((op & 0xFF) << 16) | int.from_bytes(rom[pc + 2:pc + 4], "big")
            if decoded == target:
                found.append({"pc": f"0x{pc:05X}", "kind": "JSR abs24"})
    return found


def scan_pointer_values(rom: bytes, target: int) -> list[str]:
    value = target.to_bytes(4, "big")
    return [f"0x{pc:05X}" for pc in range(0, len(rom) - 3, 2)
            if rom[pc:pc + 4] == value]


def audit(raw: bytes) -> dict:
    errors = []
    raw_fp = fingerprint(raw)
    raw_ok = (raw_fp["size_bytes"], raw_fp["crc32"], raw_fp["sha1"]) == (
        ROM_SIZE, ROM_CRC32, ROM_SHA1)
    if not raw_ok:
        return {"ok": False, "subcpu_rom": raw_fp,
                "errors": ["SubCPU ROM fingerprint does not match audited QS300 image"]}

    rom = normalize_h8_words(raw)
    normalized_sha256 = hashlib.sha256(rom).hexdigest()
    if normalized_sha256 != NORMALIZED_SHA256:
        errors.append("Normalized SubCPU ROM SHA-256 mismatch")

    windows = []
    for spec in CANDIDATE_WINDOWS:
        start, end = spec["start"], spec["end"]
        data = rom[start:end]
        digest = hashlib.sha1(data).hexdigest()
        ok = len(data) == end - start and digest == spec["sha1"]
        if not ok:
            errors.append(f"Candidate window {spec['name']} hash/length mismatch")
        windows.append({
            "name": spec["name"],
            "range": f"0x{start:05X}..0x{end:05X}",
            "length_bytes": len(data),
            "sha1": digest,
            "matches": ok,
            "description": spec["description"],
            "entry_reachability": "not proven by this audit",
        })

    accesses = scan_shadow_accesses(rom)
    counts = Counter((item["operation"], item["width"]) for item in accesses)
    store_count = sum(1 for item in accesses if item["operation"] == "store")
    load_count = len(accesses) - store_count
    canonical = "\n".join(
        f"{item['pc']:05x}:{rom[item['pc'] + 1]:02x}:"
        f"{item['address']:08x}:{rom[item['pc']:item['pc'] + 6].hex()}"
        for item in accesses
    ).encode()
    canonical_sha = hashlib.sha256(canonical).hexdigest()
    inventory = {
        "total": len(accesses),
        "stores": store_count,
        "loads": load_count,
        "byte_stores": counts[("store", "byte")],
        "word_stores": counts[("store", "word")],
        "byte_loads": counts[("load", "byte")],
        "word_loads": counts[("load", "word")],
        "canonical_sha256": canonical_sha,
    }
    if inventory != EXPECTED_INVENTORY:
        errors.append("Direct absolute MOV.B/MOV.W access inventory changed")

    stores_by_field = defaultdict(list)
    for item in accesses:
        if item["operation"] == "store":
            stores_by_field[f"0x{item['address']:08X}"].append(f"0x{item['pc']:05X}")

    direct_refs = {}
    for target in DIRECT_TARGETS:
        calls = scan_direct_calls(rom, target)
        pointers = scan_pointer_values(rom, target)
        direct_refs[f"0x{target:05X}"] = {
            "bsr_jsr_sites": calls,
            "aligned_32bit_pointer_sites": pointers,
            "no_direct_reference_found": not calls and not pointers,
        }

    return {
        "ok": not errors,
        "subcpu_rom": {**raw_fp, "matches_mame": True,
                       "normalized_sha256": normalized_sha256},
        "candidate_code_windows": windows,
        "ram_shadow_access_range": {
            "start": f"0x{RAM_START:08X}",
            "end_exclusive": f"0x{RAM_END:08X}",
            "direct_absolute_access_inventory": inventory,
            "store_pcs_by_field": dict(stores_by_field),
            "all_accesses": accesses,
        },
        "candidate_entry_references": direct_refs,
        "evidence_boundary": (
            "This audit verifies code-window bytes and aligned direct absolute MOV.B/MOV.W "
            "accesses to the RAM shadow. The candidate blocks demonstrate data movement into "
            "the shadow, but do not prove that the blocks are reached during normal voice "
            "selection, that the source structures are Yamaha factory voice descriptors, or "
            "how Voice/Element/Key/Velocity selection chooses and populates those structures. "
            "No direct aligned BSR/JSR or 32-bit pointer reference to either window start was "
            "found; indirect dispatch, a containing routine entry, computed control flow, or "
            "entry at another address remain possible."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path,
                        help="qs300.zip or directory containing xq056e0.ic09")
    args = parser.parse_args()
    try:
        report = audit(read_member(args.rom_source))
    except Exception as exc:
        report = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(report, indent=2))
    return 0 if report.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
