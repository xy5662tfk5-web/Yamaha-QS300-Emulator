#!/usr/bin/env python3
"""Audit QS300 H8 pitch-key coefficient tables and both input callers.

Read-only SubCPU ROM audit. It verifies the raw MAME chip fingerprint,
word-swap normalization, coefficient-table hashes, H8 code windows for the
Part Detune and runtime voice-state input paths, and helper call edges.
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

POSITIVE_BASE = 0x2E2FC
NEGATIVE_BASE = 0x2E3FC
TABLE_BYTES = 128 * 2
POSITIVE_SHA256 = "09b7c8d7f7d871cd95577118efb32ddc2663473d5407060bda5a8e09477156b5"
NEGATIVE_SHA256 = "8b8a95778e03b0a7f38f6be372b40d91d1c7d03699ca9549572cc3152b1d3261"

HELPER_START, HELPER_END = 0x0B3A2, 0x0B3DC
HELPER_SHA1 = "0ae0782075892adb30e96920567cdc3f96a56b84"
CALLER_START, CALLER_END = 0x0BA0A, 0x0BA36
CALLER_SHA1 = "68b473044ea08fe8b2178539b8cab575bacf7823"

# The 0x0BA0A caller receives the current Part-state pointer through this
# H8 stack-argument chain before reading Part offsets +9/+0A.
PART_ARG_START, PART_ARG_END = 0x06366, 0x0637A
PART_ARG_SHA1 = "9dc4e8f89f9aaa96d8f2891683d86e7f5795be6b"
PART_FORWARD_START, PART_FORWARD_END = 0x0B81C, 0x0B83A
PART_FORWARD_SHA1 = "38d0d19860bf6b51214a9602dc4f3e61e38822b0"
PART_READ_START, PART_READ_END = 0x0B95E, 0x0BA36
PART_READ_SHA1 = "70de9455b7380312593d4f96c3e5da0a9829b68a"

# The alternate 0x0B360 caller reads from a runtime voice-state record.
VOICE_INPUT_START, VOICE_INPUT_END = 0x0B324, 0x0B362
VOICE_INPUT_SHA1 = "e0114e9c7677fd159a199f160f72e130b7b40ea9"
VOICE_PARENT_START, VOICE_PARENT_END = 0x0B19A, 0x0B1B8
VOICE_PARENT_SHA1 = "10b7a178d070cd55ad7a7493bf10a1f034c9d42f"
VOICE_CALL_START, VOICE_CALL_END = 0x068CA, 0x068CE
VOICE_CALL_SHA1 = "28b077a023ae80cb89139b3fa9e05c19509627dc"
VOICE_SLOT_START, VOICE_SLOT_END = 0x04B06, 0x04B10
VOICE_SLOT_SHA1 = "2661ea8a49bcab54f029f9a3c70e0672ff80d21c"
VOICE_INIT_START, VOICE_INIT_END = 0x067C8, 0x068A0
VOICE_INIT_SHA1 = "d54cb34b260536820de258ef06668daf719875ee"


def read_rom(source: Path) -> bytes:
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
                f"Expected exactly one {ROM_NAME}, found {len(matches)}")
        return archive.read(matches[0])


def normalize(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM image has an odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def audit(raw: bytes) -> dict:
    errors: list[str] = []
    raw_crc = f"{zlib.crc32(raw) & 0xffffffff:08x}"
    raw_sha1 = hashlib.sha1(raw).hexdigest()
    raw_ok = (len(raw), raw_crc, raw_sha1) == (ROM_SIZE, ROM_CRC32, ROM_SHA1)
    if not raw_ok:
        return {"ok": False, "errors": ["Raw SubCPU ROM fingerprint mismatch"]}

    rom = normalize(raw)
    normalized_sha = hashlib.sha256(rom).hexdigest()
    if normalized_sha != NORMALIZED_SHA256:
        errors.append("Normalized SubCPU ROM SHA-256 mismatch")

    def table(base: int, expected_sha: str, label: str) -> dict:
        blob = rom[base:base + TABLE_BYTES]
        words = [int.from_bytes(blob[i:i + 2], "big")
                 for i in range(0, len(blob), 2)]
        digest = hashlib.sha256(blob).hexdigest()
        monotone = len(words) == 128 and all(
            left >= right for left, right in zip(words, words[1:]))
        matches = len(blob) == TABLE_BYTES and digest == expected_sha and monotone
        if not matches:
            errors.append(f"{label} coefficient table size/hash/order mismatch")
        return {
            "base": f"0x{base:05X}", "entries": len(words),
            "sha256": digest, "matches": matches,
            "first": f"0x{words[0]:04X}" if words else None,
            "last": f"0x{words[-1]:04X}" if words else None,
            "monotone_nonincreasing": monotone,
        }

    positive = table(POSITIVE_BASE, POSITIVE_SHA256, "Positive")
    negative = table(NEGATIVE_BASE, NEGATIVE_SHA256, "Negative")

    helper = rom[HELPER_START:HELPER_END]
    helper_sha = hashlib.sha1(helper).hexdigest()
    helper_ok = len(helper) == HELPER_END - HELPER_START and helper_sha == HELPER_SHA1
    if not helper_ok:
        errors.append("H8 helper 0x0B3A2 code-window hash mismatch")

    caller = rom[CALLER_START:CALLER_END]
    caller_sha = hashlib.sha1(caller).hexdigest()
    caller_ok = len(caller) == CALLER_END - CALLER_START and caller_sha == CALLER_SHA1
    if not caller_ok:
        errors.append("H8 caller 0x0BA0A code-window hash mismatch")

    def code_window(start: int, end: int, expected_sha: str,
                    label: str) -> dict:
        blob = rom[start:end]
        digest = hashlib.sha1(blob).hexdigest()
        matches = len(blob) == end - start and digest == expected_sha
        if not matches:
            errors.append(f"{label} H8 code-window hash mismatch")
        return {
            "range": f"0x{start:05X}..0x{end:05X}",
            "sha1": digest,
            "matches": matches,
        }

    part_arg = code_window(PART_ARG_START, PART_ARG_END, PART_ARG_SHA1,
                           "Part-state argument source")
    part_forward = code_window(PART_FORWARD_START, PART_FORWARD_END,
                               PART_FORWARD_SHA1, "Part-state stack forwarding")
    part_read = code_window(PART_READ_START, PART_READ_END, PART_READ_SHA1,
                            "Part-state Detune read")
    voice_input = code_window(VOICE_INPUT_START, VOICE_INPUT_END,
                              VOICE_INPUT_SHA1, "Runtime voice input")
    voice_parent = code_window(VOICE_PARENT_START, VOICE_PARENT_END,
                               VOICE_PARENT_SHA1, "Runtime voice parent")
    voice_call = code_window(VOICE_CALL_START, VOICE_CALL_END,
                             VOICE_CALL_SHA1, "Runtime voice call site")
    voice_slot = code_window(VOICE_SLOT_START, VOICE_SLOT_END,
                             VOICE_SLOT_SHA1, "Runtime voice slot allocation")
    voice_init = code_window(VOICE_INIT_START, VOICE_INIT_END,
                             VOICE_INIT_SHA1, "Runtime voice slot initialization")

    rel_call = rom[0x0B360:0x0B362]
    rel_target = 0x0B360 + 2 + (rel_call[1] if len(rel_call) == 2 else 0)
    abs_call = rom[0x0BA2C:0x0BA30]
    rel_ok = rel_call == bytes.fromhex("55 40") and rel_target == HELPER_START
    abs_ok = abs_call == bytes.fromhex("5E 00 B3 A2")
    if not rel_ok:
        errors.append("Relative BSR call from 0x0B360 does not target 0x0B3A2")
    if not abs_ok:
        errors.append("Absolute JSR call at 0x0BA2C does not target 0x0B3A2")

    return {
        "ok": not errors,
        "subcpu_rom": {
            "size_bytes": len(raw), "crc32": raw_crc, "sha1": raw_sha1,
            "matches_mame": raw_ok, "normalized_sha256": normalized_sha,
            "normalized_matches": normalized_sha == NORMALIZED_SHA256,
        },
        "positive_table": positive,
        "negative_table": negative,
        "helper": {
            "range": f"0x{HELPER_START:05X}..0x{HELPER_END:05X}",
            "sha1": helper_sha, "matches": helper_ok,
            "operation": (
                "global mode 1 selects key 0x45; otherwise use normalized MIDI key; "
                "choose positive/negative coefficient table by input sign; perform "
                "MULXU.W and return the upper product word, negating the full 32-bit "
                "product in the negative branch"
            ),
        },
        "caller": {
            "range": f"0x{CALLER_START:05X}..0x{CALLER_END:05X}",
            "sha1": caller_sha, "matches": caller_ok,
            "input_formula": (
                "(field9 << 8) + (sign_extend(field10) << 4) - 0x0800, "
                "with 16-bit wraparound"
            ),
            "field_semantics": (
                "the 0x0BA0A call reads Part-state offsets +9/+0A; the H8 argument "
                "chain is independently fingerprinted below and Yamaha documents "
                "Multipart nn09 as two-byte Detune with default 08 00"
            ),
            "part_state_argument": part_arg,
            "stack_forwarding": part_forward,
            "part_state_read": part_read,
        },
        "runtime_voice_caller": {
            "input_window": voice_input,
            "input_formula": (
                "((field9 << 8) | ((field10 << 4) & 0xFF)) + 0xF800, "
                "with 16-bit wraparound; the low-byte shift is not sign-extended"
            ),
            "record_pointer_chain": {
                "parent": voice_parent,
                "call_site": voice_call,
                "slot_allocation": voice_slot,
                "slot_initialization": voice_init,
            },
            "field_semantics": (
                "runtime record +0x0A is written as the first byte of the current "
                "Part pointer; the origin/meaning of byte +0x09 is unresolved"
            ),
        },
        "call_edges": {
            "0x0B360": {
                "bytes": rel_call.hex(" "), "target": f"0x{rel_target:05X}",
                "matches": rel_ok,
            },
            "0x0BA2C": {
                "bytes": abs_call.hex(" "), "target": "0x0B3A2",
                "matches": abs_ok,
            },
        },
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
