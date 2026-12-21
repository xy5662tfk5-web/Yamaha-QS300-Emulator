#!/usr/bin/env python3
"""Verify QS300 SubCPU MEG profile/index tables and static effect lookup tables.

Reads xq056e0.ic09 from a ZIP or extracted ROM directory. ROM data is read-only
and is never written or copied into the repository.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import zipfile
import zlib
from pathlib import Path

ROM_NAME = "xq056e0.ic09"
EXPECTED_SIZE = 0x80000
EXPECTED_CRC32 = "ff0ed0f9"
EXPECTED_SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"

PROFILES = {
    "variant_0": {
        "offset_indices": (0x72E39, [0,1,2,3,4,5,6,7,8,11,12,13,16,17,18,21,23,24,28,29,30,31,32,33,34,35,63]),
        "constant_indices": (0x72E0C, [27,28,29,30,31,32,33,34,35,36,41,42,43,44,45,46,47,48,49,50,51,56,57,58,59,69,70,71,72,81,82,83,84,89,90,91,92,93,94,98,99,100,101,102,103]),
    },
    "variant_1": {
        "offset_indices": (0x72E70, [9,10,14,15,19,20,22,25,26,27]),
        "constant_indices": (0x72E54, [9,10,26,37,40,52,55,60,61,62,63,64,65,66,73,74,75,76,77,78,79,80,95,96,97,104,105,106]),
    },
    "variant_2": {
        "offset_indices": (0x72EC9, list(range(36,63))),
        "constant_indices": (0x72E7A, list(range(109,188))),
    },
    "fallback": {
        "constant_indices": (0x72EE4, [1,2,3,4,5,6,7,8,12,13,14,15,17,18,19,20,21,22,23,24,88,189,190]),
    },
}

BYTE_TABLES = {
    "coefficient_group_1": (0x72F97, [114,113,111,115]),
    "coefficient_group_2": (0x72F9B, [124,123,122,125]),
    "coefficient_group_3": (0x72F9F, [139,138,137,140]),
    "coefficient_group_4": (0x72FA3, [144,143,142,145]),
    "parameter_2_lfo_am_depth": (0x72F86, [117]),
    "parameter_2_lfo_am_depth_2": (0x72F89, [133]),
    "parameter_2_lfo_am_depth_3": (0x72F8C, [149]),
    "parameter_2_lfo_am_depth_4": (0x72F8E, [165]),
    "parameter_3_pm_depth": (0x73057, [175]),
    "parameter_3_pm_depth_2": (0x73056, [171]),
    "parameter_4_phase_offset": (0x7308B, [58,40,41,51,52,59,45,46,56,57]),
    "parameter_10_wet_dry": (0x730A4, [178,180,181,184,185,187]),
    "eq_low_source": (0x72F34, [127,126,128]),
    "eq_low_destination": (0x72F3A, [153,152,154]),
    "eq_high_source": (0x72F37, [168,167,169]),
    "eq_high_destination": (0x72F3D, [156,155,157]),
}

WORD_TABLES = {
    "scalar_parameter_lut": (0x6E6D4,128,0,886,"4d164356bad00694204cd9271498596bd0ca547b"),
    "phase_difference_lut": (0x6F0FE,128,0,500,"a95f81f640ee75d4a16c90013a2ea2f13c062446"),
    "wet_dry_lut": (0x6EEFA,129,0,512,"cf609c896a8dfc5b632e44037d3c1648db3602ad"),
}

def read_rom(source: Path) -> bytes:
    if source.is_dir():
        path = source / ROM_NAME
        if not path.is_file():
            raise FileNotFoundError(f"Missing ROM: {path}")
        return path.read_bytes()
    if not zipfile.is_zipfile(source):
        raise ValueError("Input must be a ZIP archive or extracted ROM directory")
    with zipfile.ZipFile(source) as archive:
        matches = [n for n in archive.namelist() if Path(n).name.lower() == ROM_NAME.lower()]
        if len(matches) != 1:
            raise FileNotFoundError(f"Expected exactly one {ROM_NAME} in ZIP, found {len(matches)}")
        return archive.read(matches[0])

def word_swap(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM image has odd byte length")
    out = bytearray(len(data))
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)

def fingerprint(data: bytes) -> dict:
    return {
        "size_bytes": len(data),
        "crc32": f"{zlib.crc32(data) & 0xffffffff:08x}",
        "sha1": hashlib.sha1(data).hexdigest(),
    }

def word_table(rom: bytes, address: int, count: int) -> list[int]:
    end = address + count * 2
    if address < 0 or end > len(rom):
        raise ValueError(f"Word table 0x{address:X}..0x{end:X} is outside SubCPU ROM")
    return [int.from_bytes(rom[address+2*i:address+2*i+2], "big") for i in range(count)]

def audit(rom: bytes) -> dict:
    errors = []
    result = {
        "profiles": {},
        "byte_index_tables": {},
        "word_lookup_tables": {},
        "writers": {
            "constant_index_writer": "0x027732",
            "offset_index_writer": "0x027908",
            "global_meg_control_writer": "0x027F7A",
            "profile_dispatcher": "0x027FF2",
            "variant_2_clear": "0x01A01E",
            "common_constant_clear": ["0x0282F0","0x0283DE"],
        },
        "effect_handlers": {
            "rotary_speaker": {"selector":"0x45","handler":"0x028AEE","coefficient_groups":[1,2,3,4]},
            "tremolo": {"selector":"0x46","handler":"0x028B34","coefficient_groups":[1,2]},
        },
        "runtime_values_extracted": False,
        "complete_meg_image_extracted": False,
    }

    for profile, tables in PROFILES.items():
        profile_result = {}
        for kind, (address, expected) in tables.items():
            actual = list(rom[address:address+len(expected)])
            limit = 0x40 if kind == "offset_indices" else 0xC0
            exact = actual == expected and all(x < limit for x in actual)
            if not exact:
                errors.append(f"{profile}.{kind} mismatch or out-of-range index at 0x{address:X}")
            base = 0x180 if kind == "offset_indices" else 0x200
            profile_result[kind] = {
                "rom_address": f"0x{address:05X}",
                "count": len(actual),
                "indices": actual,
                "swp00_byte_addresses": [f"0x{base+2*x:03X}" for x in actual],
                "matches_expected": exact,
            }
        result["profiles"][profile] = profile_result

    for name, (address, expected) in BYTE_TABLES.items():
        actual = list(rom[address:address+len(expected)])
        exact = actual == expected and all(x < 0xC0 for x in actual)
        if not exact:
            errors.append(f"{name} mismatch or invalid MEG constant index at 0x{address:X}")
        result["byte_index_tables"][name] = {
            "rom_address": f"0x{address:05X}",
            "indices": actual,
            "swp00_constant_byte_addresses": [f"0x{0x200+2*x:03X}" for x in actual],
            "matches_expected": exact,
        }

    for name, (address,count,min_value,max_value,expected_sha1) in WORD_TABLES.items():
        values = word_table(rom,address,count)
        table_sha1 = hashlib.sha1(rom[address:address+2*count]).hexdigest()
        monotonic = all(values[i] <= values[i+1] for i in range(len(values)-1))
        exact = monotonic and min(values)==min_value and max(values)==max_value and table_sha1==expected_sha1
        if not exact:
            errors.append(f"{name} exact hash/range/monotonicity check failed")
        result["word_lookup_tables"][name] = {
            "rom_address": f"0x{address:05X}",
            "entry_count": count,
            "value_width_bits": 16,
            "value_order": "big-endian words in normalized ROM",
            "min": min(values),
            "max": max(values),
            "sha1": table_sha1,
            "expected_sha1": expected_sha1,
            "monotonic": monotonic,
            "matches_audited_values": exact,
        }

    result["errors"] = errors
    result["ok"] = not errors
    return result

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source",type=Path,help="ZIP archive or directory containing xq056e0.ic09")
    args = parser.parse_args()
    try:
        raw = read_rom(args.rom_source)
    except Exception as exc:
        print(json.dumps({"ok":False,"errors":[str(exc)]},indent=2))
        return 2

    raw_fp = fingerprint(raw)
    if (raw_fp["size_bytes"] != EXPECTED_SIZE or raw_fp["crc32"] != EXPECTED_CRC32
            or raw_fp["sha1"] != EXPECTED_SHA1):
        print(json.dumps({"ok":False,"source_rom":raw_fp,
            "errors":["SubCPU ROM fingerprint does not match the audited QS300 image"]},indent=2))
        return 2

    result = audit(word_swap(raw))
    result["source_rom"] = {"member":ROM_NAME,"raw_fingerprint":raw_fp}
    result["normalization"] = "MAME ROM_LOAD16_WORD_SWAP"
    result["model_boundary"] = (
        "Static profile/index maps and lookup tables only. Runtime coefficient words depend on "
        "live QS300 SubCPU RAM and effect/part state; no complete MEG image is extracted."
    )
    print(json.dumps(result,indent=2))
    return 0 if result["ok"] else 2

if __name__ == "__main__":
    raise SystemExit(main())
