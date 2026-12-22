#!/usr/bin/env python3
"""Audit the QS300 MainCPU -> SubCPU mailbox and SubCPU input queue.

This is a read-only ROM audit. It verifies Main CPU and SubCPU chip
fingerprints, checks known byte-store/read/queue code windows, and scans
aligned H8 MOV.B absolute-address instruction encodings. The MAME driver
mapping is documented separately from what the ROM byte scan proves.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import zipfile
import zlib
from pathlib import Path

ROM_EXPECTED = {
    "xq055e0.ic04": (0x100000, "abdbcc1f", "998c3cd5b14d407cb0e1fcdea9a9f585cf73fe5a"),
    "xq320e0.ic24": (0x100000, "5fe1a151", "7e06716795fdd24e33a922a1f3fe77e6082b2abb"),
    "xq056e0.ic09": (0x080000, "ff0ed0f9", "be80b5e7c701db708e435c2c825d562cf20a284e"),
}
SUBCPU_MAILBOX = 0x00400000
MAINCPU_MAILBOX = 0x00420000
BANK_FLAG = 0x00611F03

MAIN_WRITER_SITES = {
    0x00F63A: bytes.fromhex("6a ac 00 42 00 00"),
    0x00FA5C: bytes.fromhex("6a ac 00 42 00 00"),
}

# Two independent byte-send loops. Each polls the H8 status byte at 0xFFFFD3
# (bit 6) before moving the next byte to the MainCPU->SubCPU latch.
MAIN_SENDER_WINDOWS = {
    "buffer_sender_er5": (
        0x00F61C,
        bytes.fromhex(
            "5e 0f af 1a 0f 85 0d 16 79 00 00 05 5e 00 1b 78 "
            "40 16 6a 2c 00 ff ff d3 73 6c 46 f6 68 5c 6a ac "
            "00 42 00 00 1b 56 0b 75 0d 66 46 e6"
        ),
    ),
    "buffer_sender_er6": (
        0x00FA46,
        bytes.fromhex(
            "1b 78 7a 06 00 60 37 d0 40 22 6a 2c 00 ff ff d3 73 6c "
            "46 f6 68 6c 6a ac 00 42 00 00 6b 24 00 60 39 dc "
            "1b 54 6b a4 00 60 39 dc 0b 76"
        ),
    ),
}

# Three verified MainCPU call sites prepare a 4-byte buffer at 0x6042C0
# and pass its address and length to the sender routine at 0x00F61C.
MAIN_PACKET_CALL_CANDIDATES = {
    0x003BD8: bytes.fromhex("79 01 00 04 7a 00 00 60 42 c0 5e 00 f6 1c"),
    0x003C06: bytes.fromhex("79 01 00 04 7a 00 00 60 42 c0 5e 00 f6 1c"),
    0x003C34: bytes.fromhex("79 01 00 04 7a 00 00 60 42 c0 5e 00 f6 1c"),
}

SUBCPU_SITES = {
    "mailbox_vector": (0x00040, bytes.fromhex("00 00 14 f0")),
    "mailbox_latch_read": (0x0150C, bytes.fromhex("6a 28 00 40 00 00")),
    "queue_call_1": (0x01536, bytes.fromhex("5c 00 01 ba")),
    "queue_call_2": (0x01542, bytes.fromhex("5c 00 01 ae")),
    "queue_writer": (0x016FC, bytes.fromhex(
        "79 11 00 01 79 61 03 ff 78 10 6a a8 00 61 11 32 6b a1 00 61 11 30"
    )),
}


def read_member(source: Path, member: str) -> bytes:
    if source.is_dir():
        path = source / member
        if not path.is_file():
            raise FileNotFoundError(f"Missing ROM member: {path}")
        return path.read_bytes()
    if not zipfile.is_zipfile(source):
        raise ValueError("Input must be a ZIP archive or extracted ROM directory")
    with zipfile.ZipFile(source) as archive:
        matches = [n for n in archive.namelist() if Path(n).name.lower() == member.lower()]
        if len(matches) != 1:
            raise FileNotFoundError(f"Expected exactly one {member}, found {len(matches)}")
        return archive.read(matches[0])


def fingerprint(data: bytes) -> dict:
    return {"size_bytes": len(data), "crc32": f"{zlib.crc32(data) & 0xffffffff:08x}",
            "sha1": hashlib.sha1(data).hexdigest()}


def matches_expected(data: bytes, expected: tuple[int, str, str]) -> bool:
    value = fingerprint(data)
    return (value["size_bytes"], value["crc32"], value["sha1"]) == expected


def normalize_h8_words(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM image has odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def scan_movb_abs32_writes(rom: bytes, address: int) -> list[dict]:
    target = address.to_bytes(4, "big")
    found = []
    for pc in range(0, len(rom) - 6, 2):
        opcode = rom[pc:pc + 2]
        if opcode[0] == 0x6A and (opcode[1] & 0xF0) == 0xA0 and rom[pc + 2:pc + 6] == target:
            found.append({
                "pc": f"0x{pc:06X}",
                "instruction_bytes": rom[pc:pc + 6].hex(" "),
                "source_register_encoding": f"0x{opcode[1] & 0x0F:X}",
            })
    return found


def audit(source: Path) -> dict:
    errors = []
    raw = {name: read_member(source, name) for name in ROM_EXPECTED}
    rom_report = {}
    for name, data in raw.items():
        expected = ROM_EXPECTED[name]
        ok = matches_expected(data, expected)
        rom_report[name] = {**fingerprint(data), "matches_mame": ok}
        if not ok:
            errors.append(f"{name} fingerprint mismatch")

    main0 = normalize_h8_words(raw["xq055e0.ic04"])
    main1 = normalize_h8_words(raw["xq320e0.ic24"])
    sub = normalize_h8_words(raw["xq056e0.ic09"])
    main = main0 + main1
    main_fp = fingerprint(main)
    expected_main = (0x200000, "938e8f14", "094f1a606ac2394a81e07b6cbbc187a997ee1081")
    main_ok = (main_fp["size_bytes"], main_fp["crc32"], main_fp["sha1"]) == expected_main
    if not main_ok:
        errors.append("Assembled Main CPU fingerprint mismatch")

    main_sites = []
    for pc, expected in MAIN_WRITER_SITES.items():
        actual = main[pc:pc + len(expected)]
        ok = actual == expected
        if not ok:
            errors.append(f"Main CPU mailbox byte-store signature mismatch at 0x{pc:06X}")
        main_sites.append({
            "pc": f"0x{pc:06X}", "bytes": actual.hex(" "),
            "matches_expected": ok,
            "instruction": "MOV.B from an H8 byte register to absolute MainCPU address 0x420000",
        })

    sender_windows = {}
    for name, (pc, expected) in MAIN_SENDER_WINDOWS.items():
        actual = main[pc:pc + len(expected)]
        ok = actual == expected
        if not ok:
            errors.append(f"MainCPU {name} byte-send window mismatch at 0x{pc:06X}")
        sender_windows[name] = {
            "pc": f"0x{pc:06X}",
            "length_bytes": len(expected),
            "sha1": hashlib.sha1(actual).hexdigest(),
            "matches_expected": ok,
            "behavior": (
                "polls H8 status address 0xFFFFD3 bit 6, reads the next buffer byte, "
                "writes it to mailbox 0x420000 and updates the transfer pointer/counter"
            ),
        }

    packet_call_candidates = []
    for pc, expected in MAIN_PACKET_CALL_CANDIDATES.items():
        actual = main[pc:pc + len(expected)]
        ok = actual == expected
        if not ok:
            errors.append(f"MainCPU packet-buffer sender signature mismatch at 0x{pc:06X}")
        packet_call_candidates.append({
            "pc": f"0x{pc:06X}",
            "bytes": actual.hex(" "),
            "matches_expected": ok,
            "buffer_address": "0x006042C0",
            "length_argument": 4,
            "sender_target": "0x00F61C",
            "reachable_call_proven": False,
        })

    all_main_writes = scan_movb_abs32_writes(main, MAINCPU_MAILBOX)
    sub_flag_writes = scan_movb_abs32_writes(sub, BANK_FLAG)
    if not sub_flag_writes or sub_flag_writes[0]["pc"] != "0x00024A6" or len(sub_flag_writes) != 1:
        errors.append("SubCPU direct absolute MOV.B write scan for 0x611F03 changed")

    sub_sites = {}
    for name, (pc, expected) in SUBCPU_SITES.items():
        actual = sub[pc:pc + len(expected)]
        ok = actual == expected
        if not ok:
            errors.append(f"SubCPU {name} signature mismatch at 0x{pc:05X}")
        sub_sites[name] = {"pc": f"0x{pc:05X}", "bytes": actual.hex(" "), "matches_expected": ok}

    queue_targets = []
    for name in ("queue_call_1", "queue_call_2"):
        pc = SUBCPU_SITES[name][0]
        actual = sub[pc:pc + 4]
        displacement = int.from_bytes(actual[2:4], "big", signed=True)
        target = pc + 4 + displacement
        queue_targets.append({"site": name, "target": f"0x{target:05X}", "is_queue_put_helper": target == 0x16F4})
        if target != 0x16F4:
            errors.append(f"{name} no longer branches to 0x016F4")

    return {
        "ok": not errors,
        "roms": rom_report,
        "assembled_maincpu": {**main_fp, "matches_expected": main_ok},
        "maincpu_to_subcpu_latch": {
            "maincpu_address": "0x420000",
            "verified_byte_store_sites": main_sites,
            "verified_buffer_sender_loops": sender_windows,
            "packet_buffer_call_candidates": packet_call_candidates,
            "transfer_protocol": (
                "The two verified send loops wait for the mailbox-ready status bit before each byte. "
                "They load a byte from a RAM buffer and write it to 0x420000. Three ROM byte patterns "
                "resemble four-byte buffer/count setup followed by a call to 0xF61C, but their "
                "reachability is not established. The command meaning of the payload bytes is "
                "not decoded by this audit."
            ),
            "aligned_absolute_MOVB_store_scan_count": len(all_main_writes),
            "scan_examples": all_main_writes[:16],
            "subcpu_latch_address": "0x400000",
            "mame_driver_semantics": {
                "mainmap": "0x420000 read=mlatch_r, write=slatch_w",
                "submap": "0x400000 read=slatch_r, write=mlatch_w",
                "slatch_w": "stores the byte, marks the latch full, and asserts SubCPU input line 4",
                "slatch_r": "returns the latched byte; on a side-effecting read it clears the full flag and SubCPU input line 4",
                "source_url": "https://github.com/mamedev/mame/blob/master/src/mame/yamaha/ymqs300.cpp",
            },
            "interpretation": (
                "The ROM byte-store sites write to the MainCPU mailbox address. "
                "The MAME QS300 machine map connects that write to the SubCPU interrupt latch. "
                "This establishes the CPU-to-CPU origin of the byte stream, not the semantic meaning of every byte."
            ),
        },
        "subcpu_interrupt_to_queue": {
            "vector_and_handler_sites": sub_sites,
            "queue_put_targets": queue_targets,
            "queue_writer": (
                "The helper at 0x016F4 increments a 10-bit write index at 0x611130, "
                "stores incoming R0L at 0x611132 + ER1, and writes the updated index back."
            ),
        },
        "bank_flag_direct_write_scan": {
            "ram_address": "0x611F03",
            "direct_absolute_MOVB_store_count": len(sub_flag_writes),
            "matches": sub_flag_writes,
            "boundary": (
                "Only direct absolute MOV.B stores are counted. Indexed/register-indirect writes, "
                "DMA-like transfers, or code-generated addresses are not excluded by this scan."
            ),
        },
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path, help="qs300.zip or extracted directory containing the three CPU ROM chips")
    args = parser.parse_args()
    try:
        report = audit(args.rom_source)
    except Exception as exc:
        report = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(report, indent=2))
    return 0 if report.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
