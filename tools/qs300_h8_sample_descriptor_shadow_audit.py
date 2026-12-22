#!/usr/bin/env python3
"""Read-only audit of a QS300 SubCPU sample-record -> AWM2 RAM-shadow path.

This verifies concrete H8 byte windows and a caller edge. It does not claim
that the record schema is a complete factory Voice or that all entry paths are known.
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
WINDOW_START, WINDOW_END = 0x0B21E, 0x0B26C
WINDOW_SHA1 = "97af31784f1df5d64ff3399216c0a272494b9e26"
CALL_PC = 0x0B1CE
CALL_BYTES = bytes.fromhex("55 4e")
CALL_TARGET = 0x0B21E
STATIC_POINTER_SETUP_PC = 0x064E4
STATIC_POINTER_SETUP_BYTES = bytes.fromhex("7a 10 00 03 b6 ea")
POINTER_LOAD_PC = 0x0B21E
POINTER_LOAD_BYTES = bytes.fromhex("01 00 6b 20 00 61 15 ca")
POINTER_WRITERS = [
    (0x064EA, bytes.fromhex("01 00 6b a0 00 61 15 ca"), "ER0",
     "static pointer 0x0003B6EA loaded immediately before this store"),
    (0x09F72, bytes.fromhex("01 00 6b a3 00 61 15 ca"), "ER3",
     "dynamically computed pointer; source expression not decoded here"),
]
# (load PC, expected load, record offset, store PC, expected store, shadow RAM)
COPIES = [
    (0x0B226, bytes.fromhex("6e 09 00 13"), 0x13, 0x0B22A,
     bytes.fromhex("6a a9 00 61 1f a8"), 0x611FA8),
    (0x0B230, bytes.fromhex("6e 09 00 14"), 0x14, 0x0B234,
     bytes.fromhex("6a a9 00 61 1f a9"), 0x611FA9),
    (0x0B23A, bytes.fromhex("6f 01 00 16"), 0x16, 0x0B23E,
     bytes.fromhex("6a a1 00 61 1f c2"), 0x611FC2),
    (0x0B23A, bytes.fromhex("6f 01 00 16"), 0x16, 0x0B244,
     bytes.fromhex("6a a9 00 61 1f c3"), 0x611FC3),
    (0x0B24A, bytes.fromhex("6f 01 00 18"), 0x18, 0x0B24E,
     bytes.fromhex("6a a1 00 61 1f bc"), 0x611FBC),
    (0x0B24A, bytes.fromhex("6f 01 00 18"), 0x18, 0x0B254,
     bytes.fromhex("6a a9 00 61 1f bd"), 0x611FBD),
    (0x0B25A, bytes.fromhex("6f 01 00 1a"), 0x1A, 0x0B25E,
     bytes.fromhex("6a a1 00 61 1f be"), 0x611FBE),
    (0x0B25A, bytes.fromhex("6f 01 00 1a"), 0x1A, 0x0B264,
     bytes.fromhex("6a a9 00 61 1f bb"), 0x611FBB),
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
        names = [n for n in archive.namelist() if Path(n).name.lower() == ROM_NAME.lower()]
        if len(names) != 1:
            raise FileNotFoundError(f"Expected exactly one {ROM_NAME}, found {len(names)}")
        return archive.read(names[0])


def normalize(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM has odd length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def audit(raw: bytes) -> dict:
    errors = []
    crc = f"{zlib.crc32(raw) & 0xffffffff:08x}"
    sha1 = hashlib.sha1(raw).hexdigest()
    rom_ok = len(raw) == ROM_SIZE and crc == ROM_CRC32 and sha1 == ROM_SHA1
    if not rom_ok:
        errors.append("SubCPU ROM does not match the audited QS300 chip fingerprint")
    rom = normalize(raw)

    window = rom[WINDOW_START:WINDOW_END]
    window_hash = hashlib.sha1(window).hexdigest()
    window_ok = len(window) == WINDOW_END - WINDOW_START and window_hash == WINDOW_SHA1
    if not window_ok:
        errors.append("Descriptor-to-shadow code-window SHA-1/length mismatch")

    call_actual = rom[CALL_PC:CALL_PC + len(CALL_BYTES)]
    disp = call_actual[1] - 256 if call_actual[1] & 0x80 else call_actual[1]
    call_target = CALL_PC + 2 + disp
    call_ok = call_actual == CALL_BYTES and call_target == CALL_TARGET
    if not call_ok:
        errors.append("Caller at 0x0B1CE no longer resolves to descriptor-copy block 0x0B21E")

    static_setup = rom[STATIC_POINTER_SETUP_PC:STATIC_POINTER_SETUP_PC + len(STATIC_POINTER_SETUP_BYTES)]
    static_setup_ok = static_setup == STATIC_POINTER_SETUP_BYTES
    if not static_setup_ok:
        errors.append("Static descriptor pointer literal setup mismatch")

    pointer_load = rom[POINTER_LOAD_PC:POINTER_LOAD_PC + len(POINTER_LOAD_BYTES)]
    pointer_load_ok = pointer_load == POINTER_LOAD_BYTES
    if not pointer_load_ok:
        errors.append("Descriptor pointer load from RAM 0x6115CA mismatch")

    writers = []
    for pc, expected, reg, note in POINTER_WRITERS:
        actual = rom[pc:pc + len(expected)]
        ok = actual == expected
        if not ok:
            errors.append(f"Descriptor pointer writer mismatch at 0x{pc:05X}")
        writers.append({
            "pc": f"0x{pc:05X}", "bytes": actual.hex(" "),
            "register": reg, "matches": ok, "note": note,
        })

    copies = []
    for load_pc, load_expected, offset, store_pc, store_expected, shadow in COPIES:
        load_actual = rom[load_pc:load_pc + len(load_expected)]
        store_actual = rom[store_pc:store_pc + len(store_expected)]
        ok = load_actual == load_expected and store_actual == store_expected
        if not ok:
            errors.append(
                f"Descriptor field copy mismatch at load/store 0x{load_pc:05X}/0x{store_pc:05X}"
            )
        copies.append({
            "load_pc": f"0x{load_pc:05X}", "record_offset": f"0x{offset:02X}",
            "load_bytes": load_actual.hex(" "), "store_pc": f"0x{store_pc:05X}",
            "shadow_ram": f"0x{shadow:08X}", "store_bytes": store_actual.hex(" "),
            "matches": ok,
        })

    static_pointer = 0x0003B6EA
    static_value = {
        "record_address": f"0x{static_pointer:06X}",
        "offset_13_14": rom[static_pointer + 0x13:static_pointer + 0x15].hex(" "),
        "offset_16_17": rom[static_pointer + 0x16:static_pointer + 0x18].hex(" "),
        "offset_18_19": rom[static_pointer + 0x18:static_pointer + 0x1A].hex(" "),
        "offset_1a_1b": rom[static_pointer + 0x1A:static_pointer + 0x1C].hex(" "),
        "note": "Raw example bytes only; record type and semantic field values are not inferred.",
    }

    return {
        "ok": not errors,
        "subcpu_rom": {
            "file": ROM_NAME, "size_bytes": len(raw), "crc32": crc,
            "sha1": sha1, "matches_mame": rom_ok,
        },
        "code_window": {
            "range": f"0x{WINDOW_START:05X}..0x{WINDOW_END:05X}",
            "length_bytes": len(window), "sha1": window_hash, "matches": window_ok,
        },
        "caller": {
            "pc": f"0x{CALL_PC:05X}", "bytes": call_actual.hex(" "),
            "target": f"0x{call_target:05X}", "expected_target": f"0x{CALL_TARGET:05X}",
            "matches": call_ok,
        },
        "descriptor_pointer": {
            "ram_address": "0x006115CA",
            "static_setup": {
                "pc": f"0x{STATIC_POINTER_SETUP_PC:05X}",
                "bytes": static_setup.hex(" "),
                "matches": static_setup_ok,
                "literal_value": "0x0003B6EA",
            },
            "load_pc": f"0x{POINTER_LOAD_PC:05X}",
            "load_bytes": pointer_load.hex(" "), "load_matches": pointer_load_ok,
            "verified_writers": writers, "static_record_example": static_value,
        },
        "record_to_ram_shadow_copies": copies,
        "interpretation_boundary": (
            "The code block reads fields from the 32-bit pointer stored at RAM 0x6115CA and writes "
            "them into the AWM2 RAM shadow. The call edge from 0x0B1CE is verified. The block's "
            "upstream voice/key/velocity semantics, all pointer-producing paths, record schema, "
            "and full runtime entry reachability are not established by these checks."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "rom_source", type=Path,
        help="qs300.zip or directory containing xq056e0.ic09",
    )
    args = parser.parse_args()
    try:
        result = audit(read_member(args.rom_source))
    except Exception as exc:
        result = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(result, indent=2))
    return 0 if result.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
