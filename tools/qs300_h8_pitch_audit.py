#!/usr/bin/env python3
"""Audit the QS300 SubCPU pitch mantissa table and its firmware lookup sites.

The ROM is read-only. The tool verifies the raw MAME ROM fingerprint, H8
word-swap, the 1,201-word curve, and two call sites plus the indexed table read.
It does not copy ROM data into the repository or claim that the full H8 routine
has been completely decompiled.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import math
import zipfile
import zlib
from pathlib import Path

ROM_NAME = "xq056e0.ic09"
ROM_SIZE = 0x80000
ROM_CRC32 = "ff0ed0f9"
ROM_SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"
NORMALIZED_SHA256 = "3db13b212eb1dc412343ed350a4fdec7af0c5661b7ef000bddff6c3feb7753bf"
TABLE_ADDRESS = 0x2D99A
TABLE_ENTRIES = 1201
TABLE_SHA256 = "827a7952c5ae7f22cdcd0c6e2c8ee6be13ad1ca68014796f257d8d1a4a60cac8"
PITCH_ROUTINE_RANGE = (0x09B14, 0x09B88)
PITCH_ROUTINE_SHA1 = "deb7ce68510bf61433c1f915c0a43b7007cbcb95"
PITCH_RESULT_STORE = bytes.fromhex("6b a0 00 61 1f c0")
CALL_SITES = [
    {"pc": 0x0996A, "bytes": bytes.fromhex("5c 00 01 a6"), "kind": "BSR rel16", "target": 0x09B14},
    {"pc": 0x0B388, "bytes": bytes.fromhex("5e 00 9b 14"), "kind": "JSR abs24", "target": 0x09B14},
]
TABLE_READ = {
    "pc": 0x09B3A,
    "bytes": bytes.fromhex("78 10 6b 28 00 02 d9 9a"),
    "description": "MOV.W @(0x0002D99A,ER1),E0",
}


def read_member(source: Path, member: str) -> bytes:
    if source.is_dir():
        path = source / member
        if not path.is_file():
            raise FileNotFoundError(f"Missing SubCPU ROM: {path}")
        return path.read_bytes()
    if not zipfile.is_zipfile(source):
        raise ValueError("Input must be a ZIP archive or extracted ROM directory")
    with zipfile.ZipFile(source) as archive:
        matches = [name for name in archive.namelist() if Path(name).name.lower() == member.lower()]
        if len(matches) != 1:
            raise FileNotFoundError(f"Expected exactly one {member} in archive, found {len(matches)}")
        return archive.read(matches[0])


def normalize_h8_words(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM has odd byte length")
    result = bytearray(data)
    result[0::2], result[1::2] = data[1::2], data[0::2]
    return bytes(result)


def audit(source: Path) -> dict:
    errors: list[str] = []
    raw = read_member(source, ROM_NAME)
    raw_crc = f"{zlib.crc32(raw) & 0xffffffff:08x}"
    raw_sha1 = hashlib.sha1(raw).hexdigest()
    raw_ok = len(raw) == ROM_SIZE and raw_crc == ROM_CRC32 and raw_sha1 == ROM_SHA1
    if not raw_ok:
        errors.append("Raw SubCPU ROM does not match the audited QS300 chip fingerprint")

    normalized = normalize_h8_words(raw)
    normalized_sha256 = hashlib.sha256(normalized).hexdigest()
    normalized_ok = normalized_sha256 == NORMALIZED_SHA256
    if not normalized_ok:
        errors.append("Normalized SubCPU ROM SHA-256 mismatch")

    table = normalized[TABLE_ADDRESS:TABLE_ADDRESS + TABLE_ENTRIES * 2]
    table_sha256 = hashlib.sha256(table).hexdigest()
    table_hash_ok = len(table) == TABLE_ENTRIES * 2 and table_sha256 == TABLE_SHA256
    if not table_hash_ok:
        errors.append("Pitch table size or SHA-256 mismatch")

    values = [int.from_bytes(table[i * 2:i * 2 + 2], "big") for i in range(TABLE_ENTRIES)] \
        if len(table) == TABLE_ENTRIES * 2 else []
    mismatches = []
    for i, value in enumerate(values):
        expected = int(math.floor(2048.0 * math.exp2(-i / 1200.0) + 0.5))
        if value != expected:
            mismatches.append({"index": i, "actual": f"0x{value:04X}", "expected": f"0x{expected:04X}"})
            if len(mismatches) >= 8:
                break
    curve_ok = (
        len(values) == TABLE_ENTRIES and values[0] == 0x0800 and values[-1] == 0x0400
        and all(0x0400 <= value <= 0x0800 for value in values)
        and all(values[i] >= values[i + 1] for i in range(len(values) - 1))
        and not mismatches
    )
    if not curve_ok:
        errors.append("Pitch table values do not match the verified 0..1200-cent curve")

    routine_start, routine_end = PITCH_ROUTINE_RANGE
    pitch_routine = normalized[routine_start:routine_end]
    pitch_routine_sha1 = hashlib.sha1(pitch_routine).hexdigest()
    pitch_routine_ok = (
        len(pitch_routine) == routine_end - routine_start
        and pitch_routine_sha1 == PITCH_ROUTINE_SHA1
    )
    if not pitch_routine_ok:
        errors.append("Pitch routine code-window SHA-1/length mismatch")

    call_results = []
    for item in CALL_SITES:
        pc = item["pc"]
        actual = normalized[pc:pc + len(item["bytes"])]
        decoded_target = None
        if item["kind"] == "BSR rel16" and len(actual) == 4:
            displacement = int.from_bytes(actual[2:4], "big", signed=True)
            decoded_target = pc + 4 + displacement
        elif item["kind"] == "JSR abs24" and len(actual) == 4:
            decoded_target = int.from_bytes(actual[1:4], "big")
        ok = actual == item["bytes"] and decoded_target == item["target"]
        store_pc = pc + 4
        store_actual = normalized[store_pc:store_pc + len(PITCH_RESULT_STORE)]
        store_ok = store_actual == PITCH_RESULT_STORE
        if not ok:
            errors.append(f"Pitch routine call-site mismatch at 0x{pc:05X}")
        if not store_ok:
            errors.append(f"Pitch result store to 0x611FC0 mismatch after call at 0x{pc:05X}")
        call_results.append({
            "pc": f"0x{pc:05X}", "kind": item["kind"], "bytes": actual.hex(" "),
            "target": f"0x{decoded_target:05X}" if decoded_target is not None else None,
            "expected_target": f"0x{item['target']:05X}", "matches": ok,
            "result_store_pc": f"0x{store_pc:05X}",
            "result_store_bytes": store_actual.hex(" "),
            "result_stored_to_ram": "0x00611FC0 (16-bit pitch shadow)",
            "result_store_matches": store_ok,
        })

    read_pc = TABLE_READ["pc"]
    actual_read = normalized[read_pc:read_pc + len(TABLE_READ["bytes"])]
    read_ok = actual_read == TABLE_READ["bytes"]
    if not read_ok:
        errors.append("Indexed pitch-table read instruction mismatch")

    example_cents = [0, 1, 100, 500, 700, 1100, 1200]
    examples = [{"cents_index": cents, "mantissa": f"0x{values[cents]:04X}"} for cents in example_cents] \
        if values else []
    return {
        "ok": not errors,
        "rom": {
            "file": ROM_NAME, "size_bytes": len(raw), "crc32": raw_crc, "sha1": raw_sha1,
            "matches_mame": raw_ok, "normalized_sha256": normalized_sha256,
            "normalized_matches": normalized_ok,
        },
        "pitch_curve": {
            "address": f"0x{TABLE_ADDRESS:05X}", "entries": len(values), "entry_width_bytes": 2,
            "first": f"0x{values[0]:04X}" if values else None,
            "last": f"0x{values[-1]:04X}" if values else None,
            "table_sha256": table_sha256, "table_hash_matches": table_hash_ok,
            "all_values_match_curve": curve_ok, "examples": examples, "mismatches": mismatches,
        },
        "firmware_references": {
            "routine_entry": "0x09B14",
            "routine_code_window": {
                "range": f"0x{routine_start:05X}..0x{routine_end:05X}",
                "length_bytes": len(pitch_routine),
                "sha1": pitch_routine_sha1,
                "matches": pitch_routine_ok,
            },
            "call_sites": call_results,
            "pitch_to_swp00_shadow_chain": (
                "Both verified callers store the pitch routine's R0 result as a 16-bit word "
                "at RAM 0x611FC0; the verified parameter-writer block later copies "
                "0x611FC0/0x611FC1 to SWP00 pitch registers 0x680/0x681."
            ),
            "indexed_table_read": {
                "pc": f"0x{read_pc:05X}", "bytes": actual_read.hex(" "),
                "decoded": TABLE_READ["description"], "matches": read_ok,
            },
        },
        "scope_note": (
            "The 1,201 pitch mantissa entries, pitch routine code window, two call sites, "
            "indexed table read, and two result stores to RAM 0x611FC0 are verified. "
            "The downstream RAM-shadow-to-SWP00 pitch-register copy is separately verified. "
            "This still does not claim that every branch/register transformation in the H8 "
            "pitch routine or the upstream pitch-input semantics have been fully reconstructed."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path, help="qs300.zip or a directory of extracted QS300 ROMs")
    args = parser.parse_args()
    try:
        result = audit(args.rom_source)
    except Exception as exc:
        result = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(result, indent=2))
    return 0 if result.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
