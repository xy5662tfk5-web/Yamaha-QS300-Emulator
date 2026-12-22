#!/usr/bin/env python3
"""Reverse-audit QS300 Q3V/Q3A files against Yamaha 381-byte SysEx Voice dumps.

This is deliberately a probe, not a guessed Q3V decoder. It tests whether the
Common block and individual 80-byte Elements from known SysEx messages occur
verbatim in native disk files, records all candidate byte offsets, and reports
names found in each file. The Q3V record layout is only promoted to a decoder
after a reproducible, bank-wide parse has been established.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import re
import sys
import zipfile
from pathlib import Path
from typing import Any

from qs300_sysex_bank_audit import parse_smf, decode_voice

NATIVE_EXTENSIONS = {".q3v", ".q3a", ".q3s"}
VOICE_HEADER = bytes((0x43, 0x00, 0x4B, 0x02, 0x7D, 0x11))
COMMON_SIZE = 0x3D
ELEMENT_SIZE = 0x50
VOICE_SIZE = 0x17D


def offsets_of(haystack: bytes, needle: bytes, maximum: int = 32) -> list[int]:
    if not needle:
        return []
    offsets: list[int] = []
    cursor = 0
    while len(offsets) < maximum:
        pos = haystack.find(needle, cursor)
        if pos < 0:
            break
        offsets.append(pos)
        cursor = pos + 1
    return offsets


def ascii_strings(data: bytes, minimum: int = 4) -> list[dict[str, Any]]:
    result = []
    for match in re.finditer(rb"[\x20-\x7e]{%d,}" % minimum, data):
        raw = match.group(0)
        text = raw.decode("ascii", "replace").rstrip()
        if text and not text.startswith("@") and len(text) <= 64:
            result.append({"offset": match.start(), "text": text})
    return result


def extract_syx_packets(data: bytes) -> list[bytes]:
    packets = []
    pos = 0
    while True:
        start = data.find(b"\xF0", pos)
        if start < 0:
            break
        end = data.find(b"\xF7", start + 1)
        if end < 0:
            break
        packets.append(data[start + 1:end + 1])
        pos = end + 1
    return packets


def collect_voice_dumps(zip_paths: list[Path]) -> list[dict[str, Any]]:
    dumps: list[dict[str, Any]] = []
    for zip_path in zip_paths:
        try:
            with zipfile.ZipFile(zip_path) as archive:
                for name in archive.namelist():
                    suffix = Path(name).suffix.lower()
                    if suffix in (".mid", ".midi"):
                        smf = parse_smf(archive.read(name))
                        packet_sources = [
                            (track["names"], packet)
                            for track in smf["tracks"]
                            for packet in track["sysex"]
                        ]
                    elif suffix in (".syx", ".sysx"):
                        packet_sources = [([], packet) for packet in extract_syx_packets(archive.read(name))]
                    else:
                        continue
                    for track_names, packet in packet_sources:
                        if packet.startswith(b"\xF0"):
                            packet = packet[1:]
                        if len(packet) != 391 or packet[:6] != VOICE_HEADER or packet[-1] != 0xF7:
                            continue
                        decoded = decode_voice(packet, zip_path.name, name, track_names)
                        data = packet[8:8 + VOICE_SIZE]
                        common = data[:COMMON_SIZE]
                        mask = common[0x0B] & 0x0F
                        active_elements = []
                        for element_index in range(4):
                            start = COMMON_SIZE + element_index * ELEMENT_SIZE
                            raw = data[start:start + ELEMENT_SIZE]
                            if mask & (1 << element_index):
                                active_elements.append({
                                    "number": element_index + 1,
                                    "wave_number": ((raw[0] & 0x7F) << 7) | (raw[1] & 0x7F),
                                    "raw": raw,
                                })
                        dumps.append({
                            "archive": zip_path.name,
                            "source_file": name,
                            "name": decoded["name"],
                            "address": decoded["address_14bit"],
                            "element_mask": mask,
                            "elements": active_elements,
                            "common": common,
                            "payload_sha256": decoded["payload_sha256"],
                        })
        except (OSError, zipfile.BadZipFile, ValueError) as exc:
            print(f"WARNING: could not inspect {zip_path}: {exc}", file=sys.stderr)
    return dumps


def scan_native_archives(zip_paths: list[Path], known_dumps: list[dict[str, Any]]) -> dict[str, Any]:
    files_report: list[dict[str, Any]] = []
    for zip_path in zip_paths:
        try:
            with zipfile.ZipFile(zip_path) as archive:
                for entry in archive.namelist():
                    suffix = Path(entry).suffix.lower()
                    if suffix not in NATIVE_EXTENSIONS:
                        continue
                    data = archive.read(entry)
                    strings = ascii_strings(data)
                    name_matches = []
                    common_matches = []
                    element_matches = []
                    seen_payloads = set()
                    for voice in known_dumps:
                        if voice["name"]:
                            name_offsets = offsets_of(data, voice["name"].encode("ascii", "replace"), 8)
                            if name_offsets:
                                name_matches.append({
                                    "voice_name": voice["name"],
                                    "sys_ex_archive": voice["archive"],
                                    "sys_ex_file": voice["source_file"],
                                    "sys_ex_address": voice["address"],
                                    "name_offsets": name_offsets,
                                })
                        digest = voice["payload_sha256"]
                        if digest in seen_payloads:
                            continue
                        seen_payloads.add(digest)
                        common_offsets = offsets_of(data, voice["common"], 8)
                        if common_offsets:
                            common_matches.append({
                                "voice_name": voice["name"],
                                "sys_ex_archive": voice["archive"],
                                "sys_ex_file": voice["source_file"],
                                "sys_ex_address": voice["address"],
                                "common_offsets": common_offsets,
                                "element_mask": voice["element_mask"],
                                "wave_numbers": [e["wave_number"] for e in voice["elements"]],
                            })
                        for element in voice["elements"]:
                            elem_offsets = offsets_of(data, element["raw"], 8)
                            if elem_offsets:
                                element_matches.append({
                                    "voice_name": voice["name"],
                                    "element": element["number"],
                                    "wave_number": element["wave_number"],
                                    "sys_ex_archive": voice["archive"],
                                    "sys_ex_file": voice["source_file"],
                                    "element_offsets": elem_offsets,
                                })

                    file_report = {
                        "archive": zip_path.name,
                        "entry": entry,
                        "size_bytes": len(data),
                        "sha256": hashlib.sha256(data).hexdigest(),
                        "header_hex": data[:32].hex(),
                        "header_ascii": data[:16].decode("ascii", "replace"),
                        "first_256_hex": data[:256].hex(),
                        "last_64_hex": data[-64:].hex(),
                        "ascii_strings": strings[:1000],
                        "ascii_string_count": len(strings),
                        "matching_voice_names": name_matches,
                        "exact_common_block_matches": common_matches,
                        "exact_element_block_matches": element_matches,
                        "counts": {
                            "matching_names": len(name_matches),
                            "exact_common_blocks": len(common_matches),
                            "exact_element_blocks": len(element_matches),
                        },
                    }
                    files_report.append(file_report)
        except (OSError, zipfile.BadZipFile, RuntimeError) as exc:
            print(f"WARNING: could not inspect {zip_path}: {exc}", file=sys.stderr)

    unique = {v["payload_sha256"] for v in known_dumps}
    return {
        "format": "QS300_Q3V_REVERSE_AUDIT_V1",
        "source_scope": "Native Q3V/Q3A/Q3S entries compared byte-for-byte against known QS300 SysEx Voice dumps.",
        "known_sysex_voice_messages": len(known_dumps),
        "unique_sysex_voice_payloads": len(unique),
        "native_files": len(files_report),
        "files": files_report,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("."))
    parser.add_argument("--output", type=Path,
                        default=Path("reports/qs300_q3v_reverse_audit.json"))
    args = parser.parse_args()
    archives = sorted(p for p in args.root.glob("*.zip") if p.is_file())
    known = collect_voice_dumps(archives)
    result = scan_native_archives(archives, known)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2, ensure_ascii=True) + "\n",
                           encoding="utf-8")
    print(f'Known SysEx dumps: {result["known_sysex_voice_messages"]}; '
          f'unique payloads: {result["unique_sysex_voice_payloads"]}')
    print(f'Native disk files: {result["native_files"]}')
    for item in result["files"]:
        counts = item["counts"]
        print(f'{item["archive"]}:{item["entry"]}: {item["size_bytes"]} bytes; '
              f'names={counts["matching_names"]}, '
              f'common={counts["exact_common_blocks"]}, '
              f'elements={counts["exact_element_blocks"]}')
    print(f'Wrote {args.output}')
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
