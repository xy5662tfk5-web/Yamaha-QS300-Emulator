#!/usr/bin/env python3
"""Extract and fingerprint QS300 SubCPU MEG coefficient/offset ROM records.

Input may be the user's qs300.zip or a directory containing xq056e0.ic09.
No ROM bytes are written or copied to the repository. Output consists only
of parsed selector IDs, record fingerprints and (when requested) 16-bit words.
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

FAMILIES = {
    "A": {
        "selector_address": 0x38BD2,
        "selector_count": 76,
        "selector_sha1": "e87f1177e60bed8ce27f0795bdf2ceaffb654fdb",
        "record_base": 0x70B94,
        "record_stride": 0x90,
        "word_count": 72,
        "word_layout": "45 coefficient words + 27 offset words (structural correspondence)",
        "record_sha1": [
            "6f579b9c8b64cfe732879a6c0898cad8031a2f72",
            "70b6ce628b38726e98d1362b001bd4c525dc4fc8",
            "24e41241451176400e426f512f0427363afd7e48",
            "02f2448a0efa28fb092f75ad7b290747f89c91ee",
            "961393e2dd95d9d4c963f98c22afabfe25de9b4d",
            "1e4cba84126c42d47a127d4ca1ff15a6c10d4b49",
            "3bc3ffe24f2f00b66d84457ea8c8bbad59329fc2",
            "25e68bdade2124295cb888fa5d3a7650184de324",
            "d77ebb25c8471fdd5c726fae9f28626670033d9a",
            "25e8bc0c6c69e887f70f65a66bcdc7d19def3adc",
            "44a6a2e34aa21ec32ee00c68611be0de322422b7",
        ],
        "record_nonzero": [1,16,16,16,3,6,6,4,0,7,15],
    },
    "B": {
        "selector_address": 0x38BDF,
        "selector_count": 63,
        "selector_sha1": "d8dc0808911b1be12602e906a4e4438cb826772e",
        "record_base": 0x70DD4,
        "record_stride": 0x4C,
        "word_count": 38,
        "word_layout": "28 coefficient words + 10 offset words (structural correspondence)",
        "record_sha1": [
            "40c028183f1392adc091c5dc1071f861c9e1c342",
            "4941dcf13f221e79e49de839bea4e7e770fe7697",
            "12e7389cc912e31f36c69367bab223dd65b837e6",
            "156a9da98b34ebbe5e94aa3038fa52202cd08c45",
            "296eb50f6e8e6053606b28a65269006bc02572e3",
            "7e70a15aa6ee7f830ba0fed8f89a7904edaa039e",
            "eb5818824b1af812ce8189f79ce0299ea27a3323",
            "ece05370137621ead05fcf468ba546e2dab83c7a",
            "ece05370137621ead05fcf468ba546e2dab83c7a",
            "96e926e86a31e27de4d5147450f5802566701b1c",
            "dee9926ae07c906f769d22f945e87b924017e06f",
        ],
        "record_nonzero": [1,3,4,2,4,3,2,0,0,3,2],
    },
}

def read_member(source: Path) -> bytes:
    if source.is_dir():
        path = source / ROM_NAME
        if not path.is_file():
            raise FileNotFoundError(f"Missing SubCPU ROM: {path}")
        return path.read_bytes()
    if not zipfile.is_zipfile(source):
        raise ValueError("Input must be a ZIP archive or extracted ROM directory")
    with zipfile.ZipFile(source) as archive:
        matches = [n for n in archive.namelist() if Path(n).name.lower() == ROM_NAME.lower()]
        if len(matches) != 1:
            raise FileNotFoundError(f"Expected exactly one {ROM_NAME} in archive, found {len(matches)}")
        return archive.read(matches[0])

def word_swap(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM image has odd byte length")
    result = bytearray(len(data))
    result[0::2], result[1::2] = data[1::2], data[0::2]
    return bytes(result)

def sha1(data: bytes) -> str:
    return hashlib.sha1(data).hexdigest()

def read_words(rom: bytes, address: int, count: int) -> list[int]:
    end = address + count * 2
    if address < 0 or end > len(rom):
        raise ValueError(f"Record 0x{address:X}..0x{end:X} exceeds SubCPU ROM")
    return [int.from_bytes(rom[address+2*i:address+2*i+2], "big") for i in range(count)]

def audit(rom: bytes, family_name: str | None, selector: int | None,
          record_id: int | None, include_words: bool) -> dict:
    errors = []
    results = {}
    all_maps = {}
    for name, spec in FAMILIES.items():
        start = spec["selector_address"]
        count = spec["selector_count"]
        selector_bytes = rom[start:start+count]
        selector_ok = (
            len(selector_bytes) == count
            and sha1(selector_bytes) == spec["selector_sha1"]
            and all(x <= 10 for x in selector_bytes)
        )
        if not selector_ok:
            errors.append(f"Family {name}: selector map hash, length or record-ID range mismatch")
        all_maps[name] = list(selector_bytes)

        family = {
            "selector_map": {
                "rom_address": f"0x{start:05X}",
                "length_bytes": len(selector_bytes),
                "sha1": sha1(selector_bytes),
                "distinct_record_ids": sorted(set(selector_bytes)),
                "matches_audited_map": selector_ok,
                "selector_to_record_id": list(selector_bytes),
            },
            "record_pool": {
                "base_address": f"0x{spec['record_base']:05X}",
                "record_stride_bytes": spec["record_stride"],
                "record_word_count": spec["word_count"],
                "word_layout_hypothesis": spec["word_layout"],
                "records": [],
            },
        }
        for rid in range(11):
            address = spec["record_base"] + rid * spec["record_stride"]
            raw_record = rom[address:address+spec["record_stride"]]
            words = read_words(rom,address,spec["word_count"])
            actual_sha = sha1(raw_record)
            expected_sha = spec["record_sha1"][rid]
            nz = sum(x != 0 for x in words)
            good = len(raw_record) == spec["record_stride"] and actual_sha == expected_sha and nz == spec["record_nonzero"][rid]
            if not good:
                errors.append(f"Family {name} record {rid}: record fingerprint or word-count check failed")
            selected = (
                include_words and family_name == name and
                ((selector is not None and 0 <= selector < len(selector_bytes) and selector_bytes[selector] == rid) or
                 (record_id is not None and record_id == rid) or
                 (selector is None and record_id is None))
            )
            record = {
                "record_id": rid,
                "rom_address": f"0x{address:05X}",
                "byte_length": len(raw_record),
                "word_count": len(words),
                "nonzero_word_count": nz,
                "sha1": actual_sha,
                "matches_audited_record": good,
                "selected_by_table_indices": [i for i,x in enumerate(selector_bytes) if x == rid],
                "words": words if selected else None,
            }
            family["record_pool"]["records"].append(record)
        results[name] = family

    relation = (len(all_maps["A"]) >= 13 and all_maps["A"][13:] == all_maps["B"])
    if not relation:
        errors.append("Family B selector map is not the 13-byte-shifted overlapping view of family A")

    if family_name is not None:
        spec = FAMILIES[family_name]
        if selector is not None and not 0 <= selector < spec["selector_count"]:
            errors.append(f"Selector {selector} is out of range for family {family_name}")
        if record_id is not None and not 0 <= record_id <= 10:
            errors.append("Record ID must be between 0 and 10")
        if selector is not None and 0 <= selector < spec["selector_count"]:
            mapped = all_maps[family_name][selector]
            results[family_name]["selected"] = {
                "selector_index": selector,
                "record_id": mapped,
                "record_rom_address": f"0x{spec['record_base'] + mapped*spec['record_stride']:05X}",
            }
            if record_id is not None and record_id != mapped:
                errors.append("Requested selector and record_id do not identify the same record")
    elif selector is not None or record_id is not None:
        errors.append("--selector and --record-id require --family A or B")

    if family_name is not None and record_id is not None and 0 <= record_id <= 10:
        spec = FAMILIES[family_name]
        results[family_name]["selected_record"] = {
            "record_id": record_id,
            "rom_address": f"0x{spec['record_base'] + record_id*spec['record_stride']:05X}",
        }

    return {
        "ok": not errors,
        "subcpu_rom": {"member": ROM_NAME, "size_bytes": len(rom),
                       "crc32": f"{zlib.crc32(rom) & 0xffffffff:08x}",
                       "sha1": sha1(rom)},
        "normalization": "MAME ROM_LOAD16_WORD_SWAP",
        "selector_table_relation": {
            "family_A_address": "0x38BD2",
            "family_A_length": 76,
            "family_B_address": "0x38BDF",
            "family_B_length": 63,
            "relationship": "Family B is exactly Family A[13:76], an overlapping view of the same ROM bytes",
            "verified": relation,
        },
        "families": results,
        "evidence_boundary": (
            "The selector maps and 11 source records per family are verified ROM data. "
            "The 45+27 and 28+10 word partitions are inferred from the SubCPU copy loops "
            "and table lengths; individual coefficient/offset meanings are not yet assigned."
        ),
        "errors": errors,
    }

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path)
    parser.add_argument("--family", choices=("A","B"), help="Select one ROM record family")
    parser.add_argument("--selector", type=int, help="Selector-table index (not a record ID)")
    parser.add_argument("--record-id", type=int, help="Direct record ID 0..10")
    parser.add_argument("--words", action="store_true", help="Include raw big-endian 16-bit words")
    args = parser.parse_args()

    try:
        raw = read_member(args.rom_source)
    except Exception as exc:
        print(json.dumps({"ok":False,"errors":[str(exc)]},indent=2))
        return 2
    raw_crc = f"{zlib.crc32(raw) & 0xffffffff:08x}"
    raw_sha = sha1(raw)
    if len(raw) != ROM_SIZE or raw_crc != ROM_CRC32 or raw_sha != ROM_SHA1:
        print(json.dumps({"ok":False,"subcpu_rom":{"size_bytes":len(raw),"crc32":raw_crc,"sha1":raw_sha},
                          "errors":["Raw SubCPU ROM fingerprint does not match audited QS300 image"]},indent=2))
        return 2

    report = audit(word_swap(raw),args.family,args.selector,args.record_id,args.words)
    report["subcpu_rom"]["raw_crc32"] = raw_crc
    report["subcpu_rom"]["raw_sha1"] = raw_sha
    print(json.dumps(report,indent=2))
    return 0 if report["ok"] else 2

if __name__ == "__main__":
    raise SystemExit(main())
