#!/usr/bin/env python3
"""Audit QS300 H8 sample-map page selector tables and page-base calculation."""
from __future__ import annotations
import argparse
import collections
import hashlib
import json
import pathlib
import zipfile
import zlib

MEMBER = "xq056e0.ic09"
ROM_SIZE = 0x80000
CRC32 = "FF0ED0F9"
SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"

MAP_BASE = 0x3E048
MAP_PAGES = 23
PAGE_BYTES = 0x100
SELECTOR_RAM = 0x61165A
MAP_BASE_RAM = 0x61165C

TABLES = {
    "class_dispatch": {
        "offset": 0x39A02,
        "sha256": "fda4daf0fc37e11385e2bb6e4278a0f45e9456007777d8cbe17163ea3cc95938",
        "purpose": "primary page-selector table for global modes other than 1; values 0..9 are direct page numbers",
    },
    "page_selector_a": {
        "offset": 0x39A82,
        "sha256": "a76380f41d368bbe6f23d9585147f1b55acd2e46dddc4af435fe2826b749294e",
        "purpose": "observed selector-byte table; values 10..17 and 21",
    },
    "page_selector_b": {
        "offset": 0x39B02,
        "sha256": "5bd7677d743949872040216184f6d1147345cd8092720d8c0e52189c18ed668f",
        "purpose": "observed selector-byte table; values 18..20",
    },
}

EXPECTED_CODE = {
    0x693C: bytes.fromhex("78 30 6A 2A 00 03 9A 02"),
    0x6954: bytes.fromhex("78 30 6A 2A 00 03 9A 82"),
    0x6972: bytes.fromhex("78 30 6A 2A 00 03 9B 02"),
    0x6984: bytes.fromhex("6A 2B 00 03 9B 81"),
    0x695E: bytes.fromhex("6B A2 00 61 16 5A"),
    0x697C: bytes.fromhex("6B A2 00 61 16 5A"),
    0x698C: bytes.fromhex("6B A3 00 61 16 5A"),
    0x69B2: bytes.fromhex("6B 23 00 61 16 5A"),
    0x69C8: bytes.fromhex("01 00 6B A3 00 61 16 5C"),
    0x6A66: bytes.fromhex("6B 23 00 61 16 5C"),
    0x6B32: bytes.fromhex("6B 23 00 61 16 5C"),
    0x6DCA: bytes.fromhex("6B 23 00 61 16 5C"),
}
PAGE_BASE_SEQUENCE = bytes.fromhex(
    "79 0B 00 80 52 B3 17 F3 10 33 7A 13 00 03 E0 48"
)
CONTROL_FLOW_CODE = {
    0x6916: bytes.fromhex("5E 02 A3 EC 0D 05 0C 5B"),
    0x6946: bytes.fromhex("6E 6B 00 01 AB 7F 46 18"),
    0x6966: bytes.fromhex("6E 6B 00 02 46 18"),
    0x69A4: bytes.fromhex("AB 00 47 8E AB 01 47 9A AB 02 47 86 40 E2"),
    0x6E2A: bytes.fromhex("0C 8A 01 00 6B 26 00 61 15 58"),
    0x6F88: bytes.fromhex("0C A0 6E 68 00 03 5C 00 F9 84"),
}
CALL_PC = 0x6F8E
CALL_TARGET = 0x6916

def load_rom(path: pathlib.Path) -> tuple[bytes, bytes]:
    with zipfile.ZipFile(path) as archive:
        raw = archive.read(MEMBER)
    if len(raw) != ROM_SIZE:
        raise ValueError(f"{MEMBER}: expected {ROM_SIZE} bytes, got {len(raw)}")
    if f"{zlib.crc32(raw) & 0xFFFFFFFF:08X}" != CRC32:
        raise ValueError(f"{MEMBER}: raw CRC32 mismatch")
    if hashlib.sha1(raw).hexdigest() != SHA1:
        raise ValueError(f"{MEMBER}: raw SHA-1 mismatch")
    normalized = bytearray(raw)
    normalized[0::2], normalized[1::2] = raw[1::2], raw[0::2]
    return raw, bytes(normalized)

def inventory(data: bytes) -> dict:
    counts = collections.Counter(data)
    return {
        "offset": f"0x{next((t['offset'] for t in TABLES.values() if t.get('sha256') == hashlib.sha256(data).hexdigest()), 0):05X}",
        "length": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "unique_values": sorted(counts),
        "value_counts": {str(k): counts[k] for k in sorted(counts)},
        "non_default_entries": [
            {"index": i, "value": value}
            for i, value in enumerate(data)
            if value != (0 if len(set(data)) <= 10 and 0 in data else min(counts))
        ],
    }

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qs300_zip", type=pathlib.Path)
    parser.add_argument("--output", type=pathlib.Path,
                        default=pathlib.Path("reports/qs300_h8_map_page_selector_audit.json"))
    args = parser.parse_args()
    raw, rom = load_rom(args.qs300_zip)

    code_start, code_end = 0x691E, 0x69D0
    code = rom[code_start:code_end]
    code_sha1 = hashlib.sha1(code).hexdigest()
    if code_sha1 != "4ca7205ad63983ff2dc5353562198d9780a24fdb":
        raise ValueError("H8 map selector code-window fingerprint mismatch")

    table_reports = {}
    for name, spec in TABLES.items():
        offset = spec["offset"]
        data = rom[offset:offset + 128]
        digest = hashlib.sha256(data).hexdigest()
        if digest != spec["sha256"]:
            raise ValueError(f"{name} table SHA-256 mismatch")
        counts = collections.Counter(data)
        table_reports[name] = {
            "rom_offset": f"0x{offset:05X}",
            "length": len(data),
            "sha256": digest,
            "purpose_boundary": spec["purpose"],
            "unique_values": sorted(counts),
            "value_counts": {str(k): counts[k] for k in sorted(counts)},
            "non_default_entries": [
                {"index": i, "value": value}
                for i, value in enumerate(data)
                if value != (0 if name == "class_dispatch" else
                             10 if name == "page_selector_a" else 20)
            ],
        }

    code_checks = []
    for pc, expected in EXPECTED_CODE.items():
        observed = rom[pc:pc + len(expected)]
        if observed != expected:
            raise ValueError(f"H8 selector instruction mismatch at 0x{pc:05X}")
        code_checks.append({
            "pc": f"0x{pc:05X}",
            "bytes_hex": observed.hex(),
            "matches": True,
        })

    control_flow_checks = []
    for pc, expected in CONTROL_FLOW_CODE.items():
        observed = rom[pc:pc + len(expected)]
        if observed != expected:
            raise ValueError(f"H8 selector control-flow mismatch at 0x{pc:05X}")
        control_flow_checks.append({
            "pc": f"0x{pc:05X}",
            "bytes_hex": observed.hex(),
            "matches": True,
        })

    call_bytes = rom[CALL_PC:CALL_PC + 4]
    if call_bytes[:2] != bytes.fromhex("5C 00"):
        raise ValueError("H8 selector caller is not the expected BSR.W")
    call_displacement = int.from_bytes(call_bytes[2:4], "big", signed=True)
    call_target = (CALL_PC + 4 + call_displacement) & 0xFFFFFF
    if call_target != CALL_TARGET:
        raise ValueError(
            f"H8 selector caller at 0x{CALL_PC:05X} targets 0x{call_target:06X}, "
            f"expected 0x{CALL_TARGET:06X}"
        )

    page_base_pc = 0x69B8
    page_base_observed = rom[page_base_pc:page_base_pc + len(PAGE_BASE_SEQUENCE)]
    if page_base_observed != PAGE_BASE_SEQUENCE:
        raise ValueError("H8 selector-to-map-page base calculation mismatch")

    primary_selectors = set(rom[TABLES["class_dispatch"]["offset"]:
                                  TABLES["class_dispatch"]["offset"] + 128])
    selector_a_values = set(rom[TABLES["page_selector_a"]["offset"]:
                                 TABLES["page_selector_a"]["offset"] + 128])
    selector_b_values = set(rom[TABLES["page_selector_b"]["offset"]:
                                 TABLES["page_selector_b"]["offset"] + 128])
    selector_values = primary_selectors | selector_a_values | selector_b_values
    default_selector = rom[0x39B81]
    if default_selector != rom[TABLES["page_selector_b"]["offset"] + 127]:
        raise ValueError("H8 fixed alternate-mode selector differs from table B[127]")
    if default_selector != 20:
        raise ValueError(f"unexpected fixed alternate-mode default page: {default_selector}")
    invalid_selectors = sorted(v for v in selector_values if v >= MAP_PAGES)
    if invalid_selectors:
        raise ValueError(f"page selector outside 0..{MAP_PAGES - 1}: {invalid_selectors}")

    report = {
        "schema": "QS300_H8_MAP_PAGE_SELECTOR_AUDIT_V1",
        "rom": {
            "member": MEMBER,
            "raw_crc32": CRC32,
            "raw_sha1": SHA1,
            "normalized_sha256": hashlib.sha256(rom).hexdigest(),
            "normalization": "MAME ROM_LOAD16_WORD_SWAP",
        },
        "code_window": {
            "range": f"0x{code_start:05X}..0x{code_end:05X}",
            "length": len(code),
            "sha1": code_sha1,
            "instruction_checks": code_checks,
            "control_flow_checks": control_flow_checks,
        },
        "selector_control_flow": {
            "caller_pc": f"0x{CALL_PC:05X}",
            "caller_bytes_hex": call_bytes.hex(),
            "bsr_target": f"0x{call_target:05X}",
            "selector_entry_pc": f"0x{CALL_TARGET:05X}",
            "input_pair": {
                "R0H": "R2L copied from the incoming parameter at 0x06E2A",
                "R0L": "byte [ER6+0x03], with ER6 loaded from RAM 0x611558 at 0x06E2C",
            },
            "register_roles": {
                "R5H": "state-record index; state record base = 0x60C5AE + R5H*0x120",
                "R5L": "lookup index copied from R0L; indexes all three 128-byte tables",
            },
            "global_mode_byte": f"0x{0x60FDC0:08X}",
            "mode_rules": [
                "global mode 1: if state-record byte +1 is 0x7F, use table A at 0x39A82",
                "global mode 1: otherwise, if state-record byte +2 is zero, use table B at 0x39B02",
                "global mode 1: otherwise use fixed ROM byte 0x39B81, equal to table B[127] = page 20",
                "all global modes other than 1: use primary page-selector table at 0x39A02",
            ],
            "selected_page_ram": f"0x{SELECTOR_RAM:08X}",
        },
        "selector_tables": table_reports,
        "page_base_calculation": {
            "selector_ram": f"0x{SELECTOR_RAM:08X}",
            "map_base_ram": f"0x{MAP_BASE_RAM:08X}",
            "sequence_pc": f"0x{page_base_pc:05X}",
            "sequence_hex": page_base_observed.hex(),
            "operations": [
                "MOV.W #0x0080,E3",
                "MULXU.W E3,ER3 (selector × 0x0080)",
                "EXTS.L ER3",
                "SHLL.L ER3 (×2, therefore selector × 0x0100)",
                f"ADD.L #0x{MAP_BASE:08X},ER3",
                f"MOV.L ER3,@0x{MAP_BASE_RAM:08X}",
            ],
            "formula": f"map_page_base = 0x{MAP_BASE:05X} + selector * 0x100",
            "valid_page_count": MAP_PAGES,
            "observed_selector_values": sorted(selector_values),
            "selector_values_in_range": True,
        },
        "summary": {
            "primary_page_selector_values": sorted(primary_selectors),
            "alternate_page_selector_values": sorted(selector_a_values | selector_b_values),
            "all_page_selector_values_observed": sorted(selector_values),
            "selector_table_a_entries": sum(
                table_reports["page_selector_a"]["value_counts"].values()
            ),
            "selector_table_b_entries": sum(
                table_reports["page_selector_b"]["value_counts"].values()
            ),
            "page_selector_branch_logic_verified": True,
            "page_base_calculation_verified": True,
            "table_index_field_provenance_verified": "ER6+0x03",
            "semantic_identity_of_input_parameter_and_field_unresolved": True,
            "page_22_not_generated_by_these_tables": 22 not in selector_values,
        },
        "interpretation_boundary": (
            "The three tables are direct page-selector sources: 0x39A02 supplies pages "
            "0..9 for every global mode other than 1; mode 1 selects table A, table B, or "
            "the fixed page-20 default using two bytes in a per-state record. The caller "
            "loads the table index from [ER6+3], where ER6 comes from RAM pointer 0x611558. "
            "The upper byte of the input pair selects a state record at 0x60C5AE + index*0x120. "
            "The selected page is written to RAM 0x61165A and converted to a 256-byte page "
            "base at RAM 0x61165C. The machine-level source field is known, but its "
            "higher-level identity as Program, Voice, Element or another field remains "
            "unresolved. The three tables generate pages 0..21; page 22 has another path."
        ),
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report["summary"], indent=2))
    print(f"Wrote {args.output}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
