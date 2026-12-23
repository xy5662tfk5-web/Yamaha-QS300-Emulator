#!/usr/bin/env python3
"""Resolve all QS300 factory Voice Elements to ROM AWM2 key-zone descriptors.

The SubCPU ROM is normalized with MAME's ROM_LOAD16_WORD_SWAP transform.
Wave Number pointers and descriptor records are read directly from that ROM.
The independently exported samples.psv is used only as a cross-check for
loop/address/format fields. Element Address Offset is preserved raw and is
not applied until the firmware conversion has been traced.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import pathlib
import zipfile
import zlib

ROM_MEMBER = "xq056e0.ic09"
ROM_SIZE = 0x80000
ROM_CRC32 = "FF0ED0F9"
ROM_SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"
POINTER_BASE = 0x43E98
POINTER_COUNT = 247
DESCRIPTOR_BASE = 0x3F748
DESCRIPTOR_COUNT = 1141
DESCRIPTOR_SIZE = 16


def load_subcpu(rom_zip: pathlib.Path) -> bytes:
    with zipfile.ZipFile(rom_zip) as archive:
        raw = archive.read(ROM_MEMBER)
    if len(raw) != ROM_SIZE:
        raise ValueError(f"{ROM_MEMBER}: expected {ROM_SIZE} bytes, got {len(raw)}")
    if f"{zlib.crc32(raw) & 0xFFFFFFFF:08X}" != ROM_CRC32:
        raise ValueError(f"{ROM_MEMBER}: raw CRC32 mismatch")
    if hashlib.sha1(raw).hexdigest() != ROM_SHA1:
        raise ValueError(f"{ROM_MEMBER}: raw SHA-1 mismatch")
    normalized = bytearray(raw)
    normalized[0::2], normalized[1::2] = raw[1::2], raw[0::2]
    return bytes(normalized)


def load_sample_catalog(reference_zip: pathlib.Path) -> dict[int, dict]:
    with zipfile.ZipFile(reference_zip) as archive:
        lines = archive.read("qs300-samples.psv").decode("utf-8").splitlines()
    samples = {}
    for line in lines:
        if not line or line.startswith("#"):
            continue
        f = line.split("|")
        index = int(f[0].rsplit("-", 1)[1])
        samples[index] = {
            "id": f[0],
            "data_address": int(f[2], 0),
            "encoded_bytes": int(f[3], 0),
            "loop_anchor_address": int(f[4], 0),
            "pre_loop_samples": int(f[5], 0),
            "loop_samples": int(f[6], 0),
            "format": f[7],
            "format_control": int(f[8], 0),
        }
    if len(samples) != DESCRIPTOR_COUNT:
        raise ValueError(f"samples.psv: expected {DESCRIPTOR_COUNT} records, got {len(samples)}")
    return samples


def sample_data_address(loop: int, pre_loop: int, control: int) -> int:
    mode = (control >> 6) & 0x03
    if mode == 0:  # PCM16
        return loop - pre_loop * 2
    if mode == 1:  # packed PCM12
        group = -((pre_loop + 3) // 4)
        lane = (4 - (pre_loop & 3)) & 3
        return loop + group * 6 + (0, 0, 2, 4)[lane]
    if mode == 2:  # PCM8
        return loop - pre_loop
    if mode == 3:  # compressed8
        return loop if pre_loop == 0 else loop + 1 - pre_loop
    raise ValueError(f"unsupported descriptor format control 0x{control:02X}")


def read_factory(factory_json: pathlib.Path) -> list[dict]:
    data = json.loads(factory_json.read_text(encoding="utf-8"))
    records = data.get("records", [])
    if len(records) != 128:
        raise ValueError(f"factory Voice audit must contain 128 records, got {len(records)}")
    return records


def resolve(rom: bytes, samples: dict[int, dict], factory: list[dict]) -> dict:
    pointer_bytes = rom[POINTER_BASE:POINTER_BASE + POINTER_COUNT * 2]
    if len(pointer_bytes) != POINTER_COUNT * 2:
        raise ValueError("truncated Wave Number pointer table")
    pointers = [
        int.from_bytes(pointer_bytes[i:i + 2], "big")
        for i in range(0, len(pointer_bytes), 2)
    ]
    if pointers[0] != 0 or pointers[-1] != DESCRIPTOR_COUNT * DESCRIPTOR_SIZE:
        raise ValueError("Wave Number pointer-table bounds do not match descriptor table")
    if any(pointer % DESCRIPTOR_SIZE for pointer in pointers):
        raise ValueError("Wave Number pointer is not 16-byte aligned")
    if any(left > right for left, right in zip(pointers, pointers[1:])):
        raise ValueError("Wave Number pointer table is not monotonic")

    descriptors: list[dict] = []
    groups: list[dict] = []
    for wave_number in range(POINTER_COUNT - 1):
        first = pointers[wave_number] // DESCRIPTOR_SIZE
        end = pointers[wave_number + 1] // DESCRIPTOR_SIZE
        if end <= first:
            raise ValueError(f"Wave Number {wave_number} has an empty descriptor group")
        next_key = 0
        terminal_count = 0
        for index in range(first, end):
            offset = DESCRIPTOR_BASE + index * DESCRIPTOR_SIZE
            raw = rom[offset:offset + DESCRIPTOR_SIZE]
            low = raw[14]
            terminal = raw[15] == 0xFF
            high = 127 if terminal else raw[15]
            if low != next_key or low > high or high > 127:
                raise ValueError(
                    f"Wave Number {wave_number} descriptor {index}: "
                    f"key range {low}..{high}, expected start {next_key}"
                )
            if terminal:
                terminal_count += 1
                if index != end - 1:
                    raise ValueError(f"Wave Number {wave_number}: 0xFF marker is not final")
            next_key = high + 1

            pre = int.from_bytes(raw[4:6], "big")
            loop = int.from_bytes(raw[6:9], "big")
            anchor = int.from_bytes(raw[9:12], "big")
            control = raw[12]
            data_address = sample_data_address(anchor, pre, control)
            sample = samples.get(index)
            if sample is None:
                raise ValueError(f"descriptor {index}: missing samples.psv record")
            if (sample["data_address"] != data_address or
                sample["loop_anchor_address"] != anchor or
                sample["pre_loop_samples"] != pre or
                sample["loop_samples"] != loop or
                sample["format_control"] != control):
                raise ValueError(f"descriptor {index}: ROM fields disagree with samples.psv")

            descriptors.append({
                "wave_number": wave_number,
                "descriptor_index": index,
                "key_range": [low, high],
                "terminal_key_marker": terminal,
                "data_address": f"0x{data_address:06X}",
                "encoded_bytes": sample["encoded_bytes"],
                "loop_anchor_address": f"0x{anchor:06X}",
                "samples_before_loop": pre,
                "loop_samples": loop,
                "format": sample["format"],
                "format_control": f"0x{control:02X}",
                "descriptor_byte_13_raw": f"0x{raw[13]:02X}",
            })
        if next_key != 128 or terminal_count != 1:
            raise ValueError(
                f"Wave Number {wave_number}: incomplete key coverage or "
                f"terminal-marker count {terminal_count}"
            )
        groups.append({
            "wave_number": wave_number,
            "first_descriptor": first,
            "descriptor_count": end - first,
        })

    voices = []
    missing_groups = []
    note_gaps = []
    total_elements = 0
    total_intersections = 0
    nonzero_offsets = 0
    formats = collections.Counter()
    used_waves = set()

    for voice in factory:
        common = voice["subcpu_common"]
        voice_out = {
            "slot": voice["slot"],
            "name": common["name"],
            "element_switch_mask": common["element_switch_mask"],
            "elements": [],
        }
        for element in voice["elements"]:
            total_elements += 1
            wave = element["wave_number"]
            used_waves.add(wave)
            address_offset = element["address_offset"]
            if address_offset:
                nonzero_offsets += 1
            if wave >= len(groups):
                missing_groups.append((voice["slot"], element["element_number"], wave))
                continue

            group = groups[wave]
            element_low = element["note_limit_low"]
            element_high = element["note_limit_high"]
            covered_until = element_low
            zones = []
            for descriptor_index in range(
                group["first_descriptor"],
                group["first_descriptor"] + group["descriptor_count"],
            ):
                descriptor = descriptors[descriptor_index]
                desc_low, desc_high = descriptor["key_range"]
                low = max(element_low, desc_low)
                high = min(element_high, desc_high)
                if low > high:
                    continue
                if low > covered_until:
                    note_gaps.append({
                        "slot": voice["slot"],
                        "name": common["name"],
                        "element": element["element_number"],
                        "gap": [covered_until, low - 1],
                    })
                covered_until = max(covered_until, high + 1)
                zones.append({
                    "descriptor_index": descriptor_index,
                    "note_intersection": [low, high],
                    "descriptor_key_range": descriptor["key_range"],
                    "data_address": descriptor["data_address"],
                    "encoded_bytes": descriptor["encoded_bytes"],
                    "loop_anchor_address": descriptor["loop_anchor_address"],
                    "samples_before_loop": descriptor["samples_before_loop"],
                    "loop_samples": descriptor["loop_samples"],
                    "format": descriptor["format"],
                    "format_control": descriptor["format_control"],
                    "terminal_key_marker": descriptor["terminal_key_marker"],
                })
                formats[descriptor["format"]] += 1
            if covered_until <= element_high:
                note_gaps.append({
                    "slot": voice["slot"],
                    "name": common["name"],
                    "element": element["element_number"],
                    "gap": [covered_until, element_high],
                })
            total_intersections += len(zones)
            voice_out["elements"].append({
                "element_number": element["element_number"],
                "wave_number": wave,
                "element_note_range": [element_low, element_high],
                "velocity_range": [
                    element["velocity_limit_low"],
                    element["velocity_limit_high"],
                ],
                "note_shift": element["note_shift"],
                "detune_cents": element["detune"],
                "address_offset_raw": address_offset,
                "address_offset_applied": False,
                "descriptor_group": group,
                "zones": zones,
            })
        voices.append(voice_out)

    if missing_groups or note_gaps:
        raise ValueError(
            f"factory map incomplete: missing Wave groups={len(missing_groups)}, "
            f"key gaps={len(note_gaps)}"
        )
    summary = {
        "factory_voice_count": len(voices),
        "factory_active_element_count": total_elements,
        "factory_elements_with_nonzero_address_offset": nonzero_offsets,
        "distinct_factory_wave_numbers": len(used_waves),
        "wave_number_groups_in_rom": len(groups),
        "descriptor_count": len(descriptors),
        "complete_wave_number_key_maps": len(groups),
        "factory_element_descriptor_intersections": total_intersections,
        "factory_key_coverage_gaps": len(note_gaps),
        "missing_wave_groups": len(missing_groups),
        "descriptor_data_addresses_crosschecked": len(descriptors),
        "format_intersection_counts": dict(formats),
    }
    return {
        "schema": "QS300_FACTORY_VOICE_AWM2_CROSSWALK_V2",
        "source": {
            "member": ROM_MEMBER,
            "raw_crc32": ROM_CRC32,
            "raw_sha1": ROM_RAW_SHA1,
            "normalization": "MAME ROM_LOAD16_WORD_SWAP",
            "normalized_sha256": hashlib.sha256(rom).hexdigest(),
            "pointer_table_offset": f"0x{POINTER_BASE:05X}",
            "descriptor_table_offset": f"0x{DESCRIPTOR_BASE:05X}",
            "descriptor_size_bytes": DESCRIPTOR_SIZE,
        },
        "summary": summary,
        "wave_groups": groups,
        "voices": voices,
        "evidence_boundary": (
            "Wave Number pointer lookup, descriptor fields, complete MIDI key-zone "
            "maps and sample data-address derivation are cross-checked against the "
            "QS300 SubCPU ROM and descriptor-derived samples.psv. Factory Element "
            "Address Offset is retained raw and not applied. Descriptor bytes 0..3 "
            "and byte 13 remain opaque. Root pitch, pitch-word conversion, "
            "velocity/level conversion, H8 register setup, channel allocation and "
            "normal-playback reachability are not inferred by this report."
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qs300_zip", type=pathlib.Path)
    parser.add_argument("awm2_reference_zip", type=pathlib.Path)
    parser.add_argument("factory_voice_json", type=pathlib.Path)
    parser.add_argument("--output", type=pathlib.Path,
                        default=pathlib.Path("reports/qs300_factory_voice_awm2_crosswalk.json"))
    args = parser.parse_args()
    report = resolve(
        load_subcpu(args.qs300_zip),
        load_sample_catalog(args.awm2_reference_zip),
        read_factory(args.factory_voice_json),
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report["summary"], indent=2))
    print(f"Wrote {args.output} ({args.output.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
