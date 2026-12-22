#!/usr/bin/env python3
"""Inventory Yamaha QS300 Normal Voice bulk dumps embedded in Standard MIDI Files.

The scanner only reads ZIP/SMF data. It does not modify source archives or
claim that a user bank is factory-authentic. Voice messages are retained as
raw 381-byte payloads and decoded using the QS300 Common/Element field layout.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import re
import struct
import zipfile
from pathlib import Path
from typing import Any

VOICE_HEADER = bytes((0x43, 0x00, 0x4B, 0x02, 0x7D, 0x11))
VOICE_PAYLOAD_BYTES = 0x17D
COMMON_BYTES = 0x3D
ELEMENT_BYTES = 0x50


def read_vlq(data: bytes, offset: int) -> tuple[int, int]:
    value = 0
    for _ in range(4):
        if offset >= len(data):
            raise ValueError("truncated MIDI variable-length quantity")
        byte = data[offset]
        offset += 1
        value = (value << 7) | (byte & 0x7F)
        if not byte & 0x80:
            return value, offset
    raise ValueError("MIDI variable-length quantity exceeds four bytes")


def parse_smf(blob: bytes) -> dict[str, Any]:
    if len(blob) < 14 or blob[:4] != b"MThd":
        raise ValueError("not a Standard MIDI File")
    header_length = int.from_bytes(blob[4:8], "big")
    if header_length < 6 or 8 + header_length > len(blob):
        raise ValueError("invalid SMF header length")
    midi_format, track_count, division = struct.unpack(">HHH", blob[8:14])
    pos = 8 + header_length
    tracks: list[dict[str, Any]] = []
    for track_index in range(track_count):
        if pos + 8 > len(blob) or blob[pos:pos + 4] != b"MTrk":
            raise ValueError(f"missing MTrk header for track {track_index}")
        track_length = int.from_bytes(blob[pos + 4:pos + 8], "big")
        pos += 8
        track = blob[pos:pos + track_length]
        if len(track) != track_length:
            raise ValueError(f"truncated MIDI track {track_index}")
        pos += track_length

        events: list[bytes] = []
        names: list[str] = []
        i = 0
        running_status: int | None = None
        while i < len(track):
            _, i = read_vlq(track, i)
            if i >= len(track):
                raise ValueError(f"truncated event in track {track_index}")
            first = track[i]
            if first & 0x80:
                status = first
                i += 1
            elif running_status is not None:
                status = running_status
            else:
                raise ValueError(f"running status without prior status in track {track_index}")

            if status == 0xFF:
                if i >= len(track):
                    raise ValueError("truncated meta event")
                meta_type = track[i]
                i += 1
                length, i = read_vlq(track, i)
                value = track[i:i + length]
                if len(value) != length:
                    raise ValueError("truncated meta payload")
                i += length
                if meta_type in (0x03, 0x06):
                    names.append(value.decode("ascii", "replace").rstrip("\x00"))
                running_status = None
            elif status in (0xF0, 0xF7):
                length, i = read_vlq(track, i)
                value = track[i:i + length]
                if len(value) != length:
                    raise ValueError("truncated SysEx payload")
                i += length
                events.append(value)
                running_status = None
            elif status < 0xF0:
                running_status = status
                message_type = status & 0xF0
                data_length = 1 if message_type in (0xC0, 0xD0) else 2
                if i + data_length > len(track):
                    raise ValueError("truncated channel message")
                i += data_length
            else:
                running_status = None
                system_lengths = {0xF1: 1, 0xF2: 2, 0xF3: 1, 0xF6: 0}
                data_length = system_lengths.get(status, 0)
                if i + data_length > len(track):
                    raise ValueError("truncated system message")
                i += data_length
        tracks.append({"index": track_index, "names": names, "sysex": events})

    return {
        "format": midi_format,
        "track_count": track_count,
        "division": division,
        "tracks": tracks,
    }


def text_name(data: bytes) -> str:
    return data.decode("ascii", "replace").rstrip(" \x00")


def decode_voice(message: bytes, archive: str, midi_file: str,
                 track_names: list[str]) -> dict[str, Any]:
    if len(message) != 391:
        raise ValueError(f"QS300 voice message length is {len(message)}, expected 391")
    if message[:6] != VOICE_HEADER or message[-1] != 0xF7:
        raise ValueError("unexpected QS300 voice message framing")

    payload = message[8:8 + VOICE_PAYLOAD_BYTES]
    if len(payload) != VOICE_PAYLOAD_BYTES:
        raise ValueError("incorrect 381-byte voice payload")
    address = (message[6] << 7) | message[7]
    checksum = message[8 + VOICE_PAYLOAD_BYTES]
    checksum_remainder = sum(message[3:8 + VOICE_PAYLOAD_BYTES + 1]) & 0x7F
    common = payload[:COMMON_BYTES]
    element_mask = common[0x0B] & 0x0F
    elements = []
    for index in range(4):
        if not (element_mask & (1 << index)):
            continue
        start = COMMON_BYTES + index * ELEMENT_BYTES
        raw = payload[start:start + ELEMENT_BYTES]
        if len(raw) != ELEMENT_BYTES:
            raise ValueError("truncated fixed-slot Element block")
        wave_number = ((raw[0] & 0x7F) << 7) | (raw[1] & 0x7F)
        address_offset = ((raw[0x4D] & 0x7F) << 7) | (raw[0x4E] & 0x7F)
        elements.append({
            "element": index + 1,
            "wave_number": wave_number,
            "note_low": raw[0x02],
            "note_high": raw[0x03],
            "velocity_low": raw[0x04],
            "velocity_high": raw[0x05],
            "note_shift": raw[0x0F] - 0x40,
            "detune_cents": raw[0x10] - 0x40,
            "pitch_scaling_rate": raw[0x11],
            "pitch_scaling_center": raw[0x12],
            "filter_resonance": raw[0x21],
            "filter_velocity_sensitivity": raw[0x22],
            "filter_cutoff": raw[0x23],
            "element_level": raw[0x39],
            "pan": raw[0x43],
            "aeg_attack_rate": raw[0x47],
            "aeg_decay1_rate": raw[0x48],
            "aeg_decay2_rate": raw[0x49],
            "aeg_release_rate": raw[0x4A],
            "address_offset": address_offset,
            "raw_hex": raw.hex(),
        })

    return {
        "archive": archive,
        "midi_file": midi_file,
        "track_names": track_names,
        "address_14bit": address,
        "voice_slot_zero_based": address // 0x80,
        "address_remainder": address % 0x80,
        "name": text_name(common[:10]),
        "category": common[0x0A],
        "element_switch_mask": element_mask,
        "element_count": len(elements),
        "voice_level": common[0x0C],
        "velocity_sensitivity_depth": common[0x0D],
        "velocity_sensitivity_offset": common[0x0E],
        "reverb_send": common[0x0F],
        "chorus_send": common[0x10],
        "chorus_to_reverb": common[0x11],
        "variation_type_msb": common[0x12],
        "variation_type_lsb": common[0x13],
        "play_mode": common[0x20],
        "checksum": checksum,
        "checksum_remainder_mod128": checksum_remainder,
        "checksum_valid_for_encoded_address": checksum_remainder == 0,
        "elements": elements,
        "payload_sha256": hashlib.sha256(payload).hexdigest(),
        "payload_hex": payload.hex(),
    }


def extract_raw_syx(blob: bytes) -> list[bytes]:
    """Return complete raw SysEx packets (without F0, with terminating F7)."""
    packets: list[bytes] = []
    pos = 0
    while True:
        start = blob.find(b"\xF0", pos)
        if start < 0:
            break
        end = blob.find(b"\xF7", start + 1)
        if end < 0:
            break
        packets.append(blob[start + 1:end + 1])
        pos = end + 1
    return packets


def process_sysex_message(message: bytes, archive_name: str, source_file: str,
                           track_names: list[str], result: dict[str, Any]) -> None:
    if message.startswith(b"\xF0"):
        message = message[1:]
    if (len(message) == 391 and message[:6] == VOICE_HEADER
            and message[-1] == 0xF7):
        voice = decode_voice(message, archive_name, source_file, track_names)
        result["voices"].append(voice)
        result["voice_count"] += 1
        if voice["checksum_valid_for_encoded_address"]:
            result["checksum_valid_count"] += 1
        else:
            result["checksum_nonzero_count"] += 1
    elif (len(message) == 7 and message[:4] == bytes((0x43, 0x20, 0x4B, 0x11))
          and message[-1] == 0xF7):
        address = ((message[4] & 0x7F) << 7) | (message[5] & 0x7F)
        result["requests"].append({
            "archive": archive_name,
            "source_file": source_file,
            "requested_address_14bit": address,
            "requested_bank_slot_candidate": address // 0x80,
            "address_remainder": address % 0x80,
            "raw_hex": message.hex(),
        })
        result["request_count"] += 1
    else:
        result["other_sysex_count"] += 1


def scan_zip(path: Path) -> dict[str, Any]:
    result: dict[str, Any] = {
        "archive": path.name,
        "entries": [],
        "extension_counts": {},
        "midi_files": [],
        "syx_files": [],
        "voice_count": 0,
        "request_count": 0,
        "other_sysex_count": 0,
        "requests": [],
        "checksum_valid_count": 0,
        "checksum_nonzero_count": 0,
        "voices": [],
    }
    try:
        with zipfile.ZipFile(path) as archive:
            names = archive.namelist()
            extensions = collections.Counter(
                Path(name).suffix.lower() or "[no extension]"
                for name in names if not name.endswith("/")
            )
            result["extension_counts"] = dict(sorted(extensions.items()))
            result["entries"] = [
                {"name": name, "size_bytes": archive.getinfo(name).file_size}
                for name in names if not name.endswith("/")
            ]

            midi_names = [n for n in names if n.lower().endswith((".mid", ".midi"))]
            syx_names = [n for n in names if n.lower().endswith((".syx", ".sysx"))]

            for midi_name in midi_names:
                smf = parse_smf(archive.read(midi_name))
                file_result = {
                    "file": midi_name,
                    "format": smf["format"],
                    "tracks": smf["track_count"],
                    "track_names": [name for tr in smf["tracks"] for name in tr["names"]],
                    "sysex_count": sum(len(tr["sysex"]) for tr in smf["tracks"]),
                }
                result["midi_files"].append(file_result)
                for track in smf["tracks"]:
                    for raw_event in track["sysex"]:
                        process_sysex_message(
                            raw_event, path.name, midi_name, track["names"], result
                        )

            for syx_name in syx_names:
                packets = extract_raw_syx(archive.read(syx_name))
                file_result = {"file": syx_name, "sysex_count": len(packets)}
                result["syx_files"].append(file_result)
                for packet in packets:
                    process_sysex_message(packet, path.name, syx_name, [], result)

    except (OSError, zipfile.BadZipFile, ValueError) as exc:
        result["error"] = str(exc)

    result["unique_voice_names"] = len({v["name"] for v in result["voices"]})
    result["unique_voice_payloads"] = len({v["payload_sha256"] for v in result["voices"]})
    result["element_count_distribution"] = dict(collections.Counter(
        str(v["element_count"]) for v in result["voices"]))
    return result

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("."),
                        help="directory containing QS300 bank ZIP archives")
    parser.add_argument("--output", type=Path,
                        default=Path("reports/qs300_sysex_bank_inventory.json"))
    args = parser.parse_args()
    archives = sorted(p for p in args.root.glob("*.zip") if p.is_file())
    results = [scan_zip(path) for path in archives]
    document = {
        "format": "QS300_SYSEX_BANK_INVENTORY_V2",
        "source_scope": "All top-level ZIP archives in the repository; MIDI and raw SYX packets are parsed, all other entries are inventoried by name and size.",
        "archive_count": len(results),
        "archives_with_midi": sum(bool(r["midi_files"]) for r in results),
        "archives_with_raw_syx": sum(bool(r["syx_files"]) for r in results),
        "total_voice_messages": sum(r["voice_count"] for r in results),
        "total_unique_voice_payloads_within_archives": sum(r["unique_voice_payloads"] for r in results),
        "total_unique_voice_payloads_global": len({v["payload_sha256"] for r in results for v in r["voices"]}),
        "total_request_messages": sum(r["request_count"] for r in results),
        "request_address_inventory": [request for r in results for request in r["requests"]],
        "total_checksum_valid": sum(r["checksum_valid_count"] for r in results),
        "total_checksum_nonzero": sum(r["checksum_nonzero_count"] for r in results),
        "archives": results,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(document, indent=2, ensure_ascii=False) + "\n",
                           encoding="utf-8")
    for result in results:
        print(f'{result["archive"]}: {result["voice_count"]} voices, '
              f'{result["request_count"]} requests, '
              f'{result["checksum_valid_count"]} checksum-zero, '
              f'{result["checksum_nonzero_count"]} nonzero remainder')
        print(f'  entries={len(result["entries"])} extensions={result["extension_counts"]}')
        if result.get("error"):
            print(f'  WARNING: archive scan error: {result["error"]}')
        for item in result["midi_files"]:
            print(f'  MIDI {item["file"]}: {item["sysex_count"]} SysEx, tracks={item["tracks"]}, '
                  f'names={"; ".join(item["track_names"])}')
        for item in result["syx_files"]:
            print(f'  SYX  {item["file"]}: {item["sysex_count"]} packets')
    print(f'Wrote {args.output}')
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
