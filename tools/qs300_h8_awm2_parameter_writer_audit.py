#!/usr/bin/env python3
"""Verify a QS300 SubCPU RAM-shadow to SWP00 channel-parameter copy block.

Read-only fingerprint and instruction audit. This proves the listed byte
transfers, not that the RAM shadow is a factory voice descriptor or that the
block's entry path has been fully traced.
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
WINDOW_START, WINDOW_END = 0x097B8, 0x09912
WINDOW_SHA1 = "3d698a4dd6e3b261bb37658b90f98bddf6779863"
BASE_SETUP_PC = 0x097BE
BASE_SETUP_BYTES = bytes.fromhex("7a 01 00 20 00 00 0a 90")

# load PC, source RAM, store PC, SWP00 channel-relative offset
DIRECT_COPIES = [
    (0x097F4, 0x611FAC, 0x097FA, 0x0440),
    (0x09814, 0x611FB5, 0x0981A, 0x0540),
    (0x0981E, 0x611FB6, 0x09824, 0x0541),
    (0x09828, 0x611FB7, 0x0982E, 0x0580),
    (0x09832, 0x611FB8, 0x09838, 0x0581),
    (0x0983C, 0x611FB9, 0x09842, 0x05C0),
    (0x09846, 0x611FBA, 0x0984C, 0x05C1),
    (0x09876, 0x611FB3, 0x0987C, 0x0500),
    (0x09880, 0x611FB4, 0x09886, 0x0501),
    (0x0988A, 0x611FC0, 0x09890, 0x0680),
    (0x09894, 0x611FC1, 0x0989A, 0x0681),
    (0x098AE, 0x611FA8, 0x098B4, 0x0140),
    (0x098B8, 0x611FA9, 0x098BE, 0x0141),
    (0x098C6, 0x611FC2, 0x098CC, 0x06C0),
    (0x098D0, 0x611FC3, 0x098D6, 0x06C1),
    (0x098DA, 0x611FBB, 0x098E0, 0x0600),
    (0x098E4, 0x611FBC, 0x098EA, 0x0601),
    (0x098EE, 0x611FBD, 0x098F4, 0x0640),
    (0x098F8, 0x611FBE, 0x098FE, 0x0641),
    (0x09902, 0x611FAF, 0x09908, 0x0480),
    (0x0990C, 0x611FB0, 0x09912, 0x0481),
]
TRANSFORMED = [
    ("0x097C6..0x097F4", 0x097C6, 0x097F4,
     "b4aeb934b327f973a0439e0990812eef73665311",
     ["0x611FAA"], ["0x0400", "0x0401"],
     "filter/control pair is derived using arithmetic and bounds checks"),
    ("0x097FE..0x09814", 0x097FE, 0x09814,
     "f15d6c3f77be41836282c2c56044be475c5cffae",
     ["0x611FAD", "0x611FAE"], ["0x0441"],
     "two RAM bytes feed a converted output byte"),
    ("0x09850..0x09876", 0x09850, 0x09876,
     "11d75abb7791967cf2e2e926bf6ad30892d9b226",
     ["0x611FB1"], ["0x04C0", "0x04C1"],
     "attack-related pair is conditionally transformed before register writes"),
]


def read_rom(source: Path) -> bytes:
    if source.is_dir():
        path = source / ROM_NAME
        if not path.is_file():
            raise FileNotFoundError(f"Missing SubCPU ROM: {path}")
        return path.read_bytes()
    if not zipfile.is_zipfile(source):
        raise ValueError("Input must be a ZIP archive or extracted ROM directory")
    with zipfile.ZipFile(source) as archive:
        matches = [n for n in archive.namelist()
                   if Path(n).name.lower() == ROM_NAME.lower()]
        if len(matches) != 1:
            raise FileNotFoundError(f"Expected exactly one {ROM_NAME}, found {len(matches)}")
        return archive.read(matches[0])


def fp(data: bytes) -> dict:
    return {"size_bytes": len(data), "crc32": f"{zlib.crc32(data) & 0xffffffff:08x}",
            "sha1": hashlib.sha1(data).hexdigest()}


def normalize(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM image has an odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def audit(raw: bytes) -> dict:
    errors = []
    raw_fp = fp(raw)
    if (raw_fp["size_bytes"], raw_fp["crc32"], raw_fp["sha1"]) != (
            ROM_SIZE, ROM_CRC32, ROM_SHA1):
        return {"ok": False, "subcpu_rom": raw_fp,
                "errors": ["SubCPU ROM fingerprint does not match audited QS300 image"]}
    rom = normalize(raw)
    window = rom[WINDOW_START:WINDOW_END]
    window_hash = hashlib.sha1(window).hexdigest()
    window_ok = len(window) == WINDOW_END - WINDOW_START and window_hash == WINDOW_SHA1
    if not window_ok:
        errors.append("Parameter-writer code-window SHA-1/length mismatch")

    base = rom[BASE_SETUP_PC:BASE_SETUP_PC + len(BASE_SETUP_BYTES)]
    base_ok = base == BASE_SETUP_BYTES
    if not base_ok:
        errors.append("SWP00 base-pointer setup bytes mismatch")

    copies = []
    for load_pc, source, store_pc, dest in DIRECT_COPIES:
        load_expected = bytes.fromhex("6a 29") + source.to_bytes(4, "big")
        store_expected = bytes.fromhex("6e 89") + dest.to_bytes(2, "big")
        load_actual = rom[load_pc:load_pc + 6]
        store_actual = rom[store_pc:store_pc + 4]
        ok = load_actual == load_expected and store_actual == store_expected
        if not ok:
            errors.append(f"RAM-to-SWP00 transfer mismatch at 0x{load_pc:05X}/0x{store_pc:05X}")
        copies.append({
            "load_pc": f"0x{load_pc:05X}", "source_ram": f"0x{source:08X}",
            "store_pc": f"0x{store_pc:05X}", "swp00_offset": f"0x{dest:04X}",
            "verified": ok,
        })

    transformed = []
    for label, start, end, expected_sha, sources, outputs, meaning in TRANSFORMED:
        actual_sha = hashlib.sha1(rom[start:end]).hexdigest()
        ok = actual_sha == expected_sha
        if not ok:
            errors.append(f"Converted-field code hash mismatch: {label}")
        transformed.append({
            "code_range": label, "sha1": actual_sha, "matches": ok,
            "ram_inputs": sources, "swp00_outputs": outputs, "description": meaning,
        })

    return {
        "ok": not errors,
        "subcpu_rom": {**raw_fp, "matches_mame": True},
        "normalization": "MAME ROM_LOAD16_WORD_SWAP",
        "routine_candidate": {
            "code_range": f"0x{WINDOW_START:05X}..0x{WINDOW_END:05X}",
            "length_bytes": len(window), "sha1": window_hash,
            "matches_audited_window": window_ok,
            "base_setup_pc": f"0x{BASE_SETUP_PC:05X}",
            "base_setup_bytes": base.hex(" "), "base_setup_matches": base_ok,
            "base_pointer": "MOV.L #0x00200000,ER1; ADD.L ER1,ER0; subsequent indexed stores use ER0",
            "entry_reachability": "not established; this is a verified code block, not a proven voice-dispatch entry",
        },
        "direct_ram_to_swp00_byte_copies": copies,
        "converted_fields": transformed,
        "register_group_summary": {
            "0x0140-0x0141": "sample start / pre-loop position",
            "0x0400-0x0441": "filter and LFO control",
            "0x0480-0x0481": "additional LFO modulation",
            "0x04C0-0x04C1": "attack envelope (converted)",
            "0x0500-0x0501": "decay envelope",
            "0x0540-0x0541": "reverb and dry send",
            "0x0580-0x0581": "chorus and variation send",
            "0x05C0-0x05C1": "level and pan",
            "0x0600-0x0601": "sample format/control and address high",
            "0x0640-0x0641": "sample address middle and low",
            "0x0680-0x0681": "pitch word",
            "0x06C0-0x06C1": "loop count",
        },
        "evidence_boundary": (
            "This proves a RAM-shadow to SWP00 channel-register transfer path. It does not prove "
            "that 0x611FA8..0x611FC3 is a factory voice descriptor, identify the channel-index "
            "calculation on entry, or show how voice/key/velocity data populates the RAM shadow."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path,
                        help="qs300.zip or directory containing xq056e0.ic09")
    args = parser.parse_args()
    try:
        report = audit(read_rom(args.rom_source))
    except Exception as exc:
        report = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(report, indent=2))
    return 0 if report.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
