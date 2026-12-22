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


def q3v_layout_probe(data: bytes, known_dumps: list[dict[str, Any]]) -> dict[str, Any] | None:
    if not data.startswith(b"YQ3VIC") or len(data) < 0x880 + 128 * COMMON_SIZE:
        return None

    common_start = 0x880
    common_end = common_start + 128 * COMMON_SIZE
    element_pool_start = common_end
    candidate_element_slots = 280
    element_pool_end = element_pool_start + candidate_element_slots * ELEMENT_SIZE
    voices = []
    for slot in range(128):
        offset = common_start + slot * COMMON_SIZE
        common = data[offset:offset + COMMON_SIZE]
        mask = common[0x0B] & 0x0F
        voices.append({
            "slot": slot,
            "offset": offset,
            "name": common[:10].decode("ascii", "replace").rstrip(" \x00"),
            "category": common[0x0A],
            "element_switch_mask": mask,
            "element_count": mask.bit_count(),
            "voice_level": common[0x0C],
            "reverb_send": common[0x0F],
            "chorus_send": common[0x10],
            "variation_type": [common[0x12], common[0x13]],
        })

    # Resolve known SysEx voices against this exact Common table. The Element
    # bytes are then searched only in the candidate 80-byte pool and converted
    # to pool-slot indices. This yields observed pointer targets, not yet the
    # on-disk encoding of the pointer table.
    resolved = []
    unresolved_common = 0
    unresolved_elements = 0
    for voice in known_dumps:
        common_offsets = offsets_of(data[common_start:common_end], voice["common"], 4)
        common_slots = [
            (off // COMMON_SIZE) for off in common_offsets
            if off % COMMON_SIZE == 0
        ]
        if not common_slots:
            continue
        for common_slot in common_slots:
            element_refs = []
            for element in voice["elements"]:
                raw_offsets = offsets_of(
                    data[element_pool_start:element_pool_end],
                    element["raw"], 16
                )
                pool_slots = sorted({
                    off // ELEMENT_SIZE
                    for off in raw_offsets
                    if off % ELEMENT_SIZE == 0
                })
                if not pool_slots:
                    unresolved_elements += 1
                element_refs.append({
                    "element": element["number"],
                    "wave_number": element["wave_number"],
                    "pool_slots": pool_slots,
                })
            directory_offset = 0x80 + common_slot * 16
            trailer_offset = element_pool_end + common_slot * 3
            resolved.append({
                "voice_slot": common_slot,
                "name": voice["name"],
                "sys_ex_source": f'{voice["archive"]}:{voice["source_file"]}',
                "sys_ex_address": voice["address"],
                "element_mask": voice["element_mask"],
                "directory_offset": directory_offset,
                "directory_row_hex": data[directory_offset:directory_offset + 16].hex(),
                "trailer_offset": trailer_offset,
                "trailer_row_hex": data[trailer_offset:trailer_offset + 3].hex()
                    if trailer_offset + 3 <= len(data) else None,
                "elements": element_refs,
            })
    common_counts = collections.Counter(v["element_count"] for v in voices)
    return {
        "candidate_layout": {
            "common_start": common_start,
            "common_record_size": COMMON_SIZE,
            "common_record_count": 128,
            "common_end_exclusive": common_end,
            "element_pool_start": element_pool_start,
            "element_record_size": ELEMENT_SIZE,
            "candidate_element_pool_slots": candidate_element_slots,
            "candidate_element_pool_end_exclusive": element_pool_end,
            "candidate_trailer_start": element_pool_end,
            "candidate_trailer_size": max(0, len(data) - element_pool_end),
            "file_size": len(data),
        },
        "validation": {
            "common_records_parsed": len(voices),
            "active_element_count_from_common_masks": sum(v["element_count"] for v in voices),
            "element_count_distribution": dict(sorted((str(k), v) for k, v in common_counts.items())),
            "known_sysex_common_records_resolved": len(resolved),
            "known_sysex_active_elements_resolved": sum(len(v["elements"]) for v in resolved),
            "known_sysex_elements_without_aligned_pool_match": unresolved_elements,
            "common_table_exact_size": common_end - common_start == 128 * COMMON_SIZE,
            "candidate_element_pool_fits": element_pool_end <= len(data),
        },
        "common_records": voices,
        "observed_sysex_to_element_pool_refs": resolved,
        "directory_before_common_hex": data[16:common_start].hex(),
        "first_128_bytes_hex": data[:128].hex(),
        "candidate_element_pool_first_256_hex": data[element_pool_start:element_pool_start + 256].hex(),
        "candidate_element_pool_last_256_hex": data[max(element_pool_start, element_pool_end - 256):element_pool_end].hex(),
        "candidate_trailer_hex": data[element_pool_end:].hex() if element_pool_end <= len(data) else "",
    }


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
                        "q3v_layout_probe": q3v_layout_probe(data, known_dumps)
                            if suffix == ".q3v" else None,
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
