#!/usr/bin/env python3
"""Audit a candidate H8/3002 routine-pointer table in the Yamaha QS300 SubCPU ROM.

This tool verifies the raw SubCPU ROM fingerprint, applies MAME's per-word
H8 byte swap, and reports selected 32-bit ROM values that resolve to known
routine entry points. It deliberately labels the table as a candidate: the
routine that reads/dispatches through the table has not yet been proven.
No ROM bytes are written or copied to output.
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

# Candidate 256-entry block. Its reader is not yet traced; the range is based
# on the aligned run of in-ROM 32-bit destinations and the adjacent data change.
TABLE_CANDIDATE_BASE = 0x2F444
TABLE_CANDIDATE_COUNT = 256
TABLE_CANDIDATE_END = TABLE_CANDIDATE_BASE + TABLE_CANDIDATE_COUNT * 4

# Small windows are included so the known diagnostic slots remain easy to inspect.
POINTER_WINDOWS = {
    "candidate_fragment_A": (0x2F618, 6),
    "candidate_fragment_B": (0x2F824, 8),
}

ROUTINE_LABELS = {
    0x0001551A: "left-pan SWP00 sample-test wrapper",
    0x00015538: "right-pan SWP00 sample-test wrapper",
    0x00015556: "common channel-0 sample setup routine",
    0x0001563A: "channel-0 release helper",
    0x0000306E: "repeated default/fallback routine candidate",
}

ROUTINE_PREFIXES = {
    0x0001551A: bytes.fromhex("6d f6 6d f5 0c 9e 47 0c fd 0f"),
    0x00015538: bytes.fromhex("6d f6 6d f5 0c 9e 47 0c fd f0"),
}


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


def normalize_h8_words(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM has an odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def find_direct_call_candidates(rom: bytes, target: int) -> list[dict[str, int | str]]:
    """Find aligned H8 BSR rel8/rel16 and JSR abs24 encodings.

    This is a raw encoding scan, not control-flow analysis. Matches in data
    bytes are possible and must not automatically be called real xrefs.
    """
    found: list[dict[str, int | str]] = []
    for pc in range(0, len(rom) - 3, 2):
        op = int.from_bytes(rom[pc:pc + 2], "big")
        if op & 0xFF00 == 0x5500:  # BSR rel8 (H8/300H mode)
            disp = op & 0xFF
            if disp & 0x80:
                disp -= 0x100
            dest = (pc + 2 + disp) & 0xFFFFFF
            if dest == target:
                found.append({"pc": pc, "kind": "BSR rel8"})
        elif op == 0x5C00 and pc + 4 <= len(rom):  # BSR rel16
            disp = int.from_bytes(rom[pc + 2:pc + 4], "big", signed=True)
            dest = (pc + 4 + disp) & 0xFFFFFF
            if dest == target:
                found.append({"pc": pc, "kind": "BSR rel16"})
        elif op & 0xFF00 == 0x5E00 and pc + 4 <= len(rom):  # JSR abs24
            dest = ((op & 0xFF) << 16) | int.from_bytes(rom[pc + 2:pc + 4], "big")
            if dest == target:
                found.append({"pc": pc, "kind": "JSR abs24"})
    return found


def audit(raw: bytes) -> dict:
    fingerprint = {
        "size_bytes": len(raw),
        "crc32": f"{zlib.crc32(raw) & 0xFFFFFFFF:08x}",
        "sha1": hashlib.sha1(raw).hexdigest(),
    }
    fingerprint["matches_audited_qs300_subcpu"] = (
        fingerprint["size_bytes"] == ROM_SIZE
        and fingerprint["crc32"] == ROM_CRC32
        and fingerprint["sha1"] == ROM_SHA1
    )
    if not fingerprint["matches_audited_qs300_subcpu"]:
        return {"ok": False, "rom": fingerprint,
                "errors": ["SubCPU ROM fingerprint does not match the audited QS300 image"]}

    rom = normalize_h8_words(raw)
    table_values = [
        int.from_bytes(rom[address:address + 4], "big")
        for address in range(TABLE_CANDIDATE_BASE, TABLE_CANDIDATE_END, 4)
    ]
    table_counts: dict[int, int] = {}
    for value in table_values:
        table_counts[value] = table_counts.get(value, 0) + 1
    all_table_targets_in_rom = all(0 <= value < len(rom) for value in table_values)
    if not all_table_targets_in_rom:
        errors = ["Candidate 256-entry table contains a destination outside the SubCPU ROM"]
    else:
        errors = []
    table_summary = {
        "candidate_base": f"0x{TABLE_CANDIDATE_BASE:05X}",
        "entry_count": len(table_values),
        "entry_width_bytes": 4,
        "byte_length": TABLE_CANDIDATE_END - TABLE_CANDIDATE_BASE,
        "end_exclusive": f"0x{TABLE_CANDIDATE_END:05X}",
        "preceding_32bit_value": f"0x{int.from_bytes(rom[TABLE_CANDIDATE_BASE - 4:TABLE_CANDIDATE_BASE], 'big'):08X}",
        "all_destinations_inside_subcpu_rom": all_table_targets_in_rom,
        "distinct_destinations": len(table_counts),
        "most_frequent_destinations": [
            {"target": f"0x{value:08X}", "occurrences": count}
            for value, count in sorted(table_counts.items(), key=lambda item: (-item[1], item[0]))[:10]
        ],
        "diagnostic_wrapper_slots_zero_based": {
            f"0x{target:05X}": [index for index, value in enumerate(table_values) if value == target]
            for target in (0x1551A, 0x15538)
        },
        "following_bytes_after_candidate_span": rom[TABLE_CANDIDATE_END:TABLE_CANDIDATE_END + 16].hex(" "),
    }
    fragments: dict[str, list[dict[str, object]]] = {}
    for name, (start, count) in POINTER_WINDOWS.items():
        entries = []
        for index in range(count):
            address = start + index * 4
            value = int.from_bytes(rom[address:address + 4], "big")
            in_rom = 0 <= value < len(rom)
            item: dict[str, object] = {
                "rom_table_address": f"0x{address:05X}",
                "value": f"0x{value:08X}",
                "target_inside_subcpu_rom": in_rom,
            }
            if value in ROUTINE_LABELS:
                item["identified_target"] = ROUTINE_LABELS[value]
            if value in ROUTINE_PREFIXES:
                prefix = ROUTINE_PREFIXES[value]
                actual = rom[value:value + len(prefix)]
                item["known_entry_signature_matches"] = actual == prefix
                if actual != prefix:
                    errors.append(f"Routine signature mismatch at 0x{value:05X}")
            entries.append(item)
        fragments[name] = entries

    direct_calls = {
        f"0x{target:05X}": find_direct_call_candidates(rom, target)
        for target in (0x1551A, 0x15538, 0x15556, 0x1563A)
    }
    wrapper_addresses_in_table = {
        f"0x{target:05X}": any(
            int(str(entry["value"]), 16) == target
            for entries in fragments.values() for entry in entries
        )
        for target in (0x1551A, 0x15538)
    }

    return {
        "ok": not errors,
        "rom": fingerprint,
        "normalization": "MAME ROM_LOAD16_WORD_SWAP, independently on the SubCPU chip",
        "candidate_256_entry_routine_pointer_table": table_summary,
        "candidate_pointer_fragments": fragments,
        "known_diagnostic_wrappers_present_in_pointer_fragments": wrapper_addresses_in_table,
        "direct_call_encoding_scan": {
            "method": "aligned 16-bit scan for BSR rel8, BSR rel16 and JSR abs24 opcodes",
            "matches": direct_calls,
            "warning": "Raw encoding scan only; not a control-flow graph and not proof of call semantics.",
        },
        "interpretation_boundary": (
            "A 256-slot aligned block of 32-bit values at 0x2F444 has all destinations inside "
            "the SubCPU ROM; the preceding word is 0x000000FF and the bytes after 0x2F844 switch "
            "to packed non-pointer data. The diagnostic wrappers occupy zero-based slots 118 "
            "and 119 and their entry signatures match. This strongly supports a routine-pointer "
            "table hypothesis, but its reader, selector source and dispatch semantics are not "
            "established by this audit."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path,
                        help="ZIP archive or directory containing xq056e0.ic09")
    args = parser.parse_args()
    try:
        raw = read_member(args.rom_source)
        report = audit(raw)
    except Exception as exc:
        report = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(report, indent=2))
    return 0 if report.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
