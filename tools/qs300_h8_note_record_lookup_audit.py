#!/usr/bin/env python3
"""Read-only audit of the QS300 H8 note-index -> 30-byte record lookup."""
from __future__ import annotations
import argparse
import collections
import hashlib
import json
import pathlib
import zipfile
import zlib

MEMBER = "xq056e0.ic09"
ROM_SIZE = 0x80000
CRC32 = "FF0ED0F9"
SHA1 = "be80b5e7c701db708e435c2c825d562cf20a284e"
RECORD_BASE = 0x3B6EA
RECORD_SIZE = 30
RECORD_COUNT = 353
MAP_BASE = 0x3E048
MAP_END = 0x3F748
PAGE_BYTES = 0x100
PAGE_COUNT = 23
KEYS_PER_PAGE = 128
H8_PC = 0x09F52
H8_BYTES = bytes.fromhex(
    "7A020003E0480AB27A030003B6EA6E69006F100917511771"
    "0A92692117710A9301006BA3006115CA"
)

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qs300_zip", type=pathlib.Path)
    parser.add_argument("--output", type=pathlib.Path,
                        default=pathlib.Path("reports/qs300_h8_note_record_lookup_audit.json"))
    args = parser.parse_args()

    with zipfile.ZipFile(args.qs300_zip) as archive:
        raw = archive.read(MEMBER)
    if len(raw) != ROM_SIZE:
        raise ValueError(f"{MEMBER}: expected {ROM_SIZE} bytes, got {len(raw)}")
    if f"{zlib.crc32(raw) & 0xFFFFFFFF:08X}" != CRC32:
        raise ValueError(f"{MEMBER}: CRC32 mismatch")
    if hashlib.sha1(raw).hexdigest() != SHA1:
        raise ValueError(f"{MEMBER}: SHA-1 mismatch")

    rom = bytearray(raw)
    rom[0::2], rom[1::2] = raw[1::2], raw[0::2]
    rom = bytes(rom)
    observed = rom[H8_PC:H8_PC + len(H8_BYTES)]
    if observed != H8_BYTES:
        raise ValueError("H8 lookup instruction sequence mismatch")

    if RECORD_BASE + RECORD_COUNT * RECORD_SIZE != MAP_BASE:
        raise ValueError("30-byte record pool does not end at map base")
    if MAP_BASE + PAGE_COUNT * PAGE_BYTES != MAP_END:
        raise ValueError("23-page lookup region does not end at Wave descriptor base")

    record_bytes = RECORD_COUNT * RECORD_SIZE
    referenced = set()
    refs_per_record = collections.Counter()
    pages = []
    active_total = 0
    for page in range(PAGE_COUNT):
        base = MAP_BASE + page * PAGE_BYTES
        active = []
        for key in range(KEYS_PER_PAGE):
            rel = int.from_bytes(rom[base + key * 2:base + key * 2 + 2], "big")
            if rel == 0xFFFF:
                continue
            if rel % RECORD_SIZE:
                raise ValueError(f"page {page} key {key}: offset is not 30-byte aligned")
            if rel >= record_bytes:
                raise ValueError(f"page {page} key {key}: offset outside sample-record pool")
            index = rel // RECORD_SIZE
            referenced.add(index)
            refs_per_record[index] += 1
            active.append({"key_index": key, "record_index": index, "relative_offset": rel})
        active_keys = [item["key_index"] for item in active]
        ranges = []
        for key in active_keys:
            if not ranges or key != ranges[-1][1] + 1:
                ranges.append([key, key])
            else:
                ranges[-1][1] = key
        pages.append({
            "page": page,
            "rom_offset": f"0x{base:05X}",
            "active_entries": len(active),
            "empty_entries": KEYS_PER_PAGE - len(active),
            "key_index_ranges": ranges,
            "unique_record_count": len({x["record_index"] for x in active}),
            "entries": active,
        })
        active_total += len(active)

    if len(referenced) != RECORD_COUNT:
        raise ValueError(f"only {len(referenced)}/{RECORD_COUNT} pool records referenced")

    descriptor_base = 0x3F748
    descriptor_count = 1141
    descriptor_tails = collections.Counter(
        rom[descriptor_base + i * 16 + 4:descriptor_base + i * 16 + 14].hex()
        for i in range(descriptor_count)
    )
    tail_exact_matches = 0
    record_hashes = []
    for index in range(RECORD_COUNT):
        record = rom[RECORD_BASE + index * RECORD_SIZE:
                     RECORD_BASE + (index + 1) * RECORD_SIZE]
        tail_exact_matches += bool(descriptor_tails[record[19:29].hex()])
        record_hashes.append(hashlib.sha256(record).hexdigest())

    report = {
        "schema": "QS300_H8_NOTE_RECORD_LOOKUP_AUDIT_V1",
        "source": {
            "member": MEMBER,
            "raw_crc32": CRC32,
            "raw_sha1": SHA1,
            "normalized_sha256": hashlib.sha256(rom).hexdigest(),
            "normalization": "MAME ROM_LOAD16_WORD_SWAP",
        },
        "regions": {
            "record_base": f"0x{RECORD_BASE:05X}",
            "record_size": RECORD_SIZE,
            "record_count": RECORD_COUNT,
            "map_base": f"0x{MAP_BASE:05X}",
            "map_end_exclusive": f"0x{MAP_END:05X}",
            "map_page_count": PAGE_COUNT,
            "entries_per_page": KEYS_PER_PAGE,
            "descriptor_base": f"0x{descriptor_base:05X}",
        },
        "h8_lookup": {
            "pc": f"0x{H8_PC:05X}",
            "bytes_hex": observed.hex(),
            "read_index": "MOV.B @(0x006F,ER6),R1L",
            "index_scale": "SHLL.B (index * 2)",
            "lookup_value": "BE16 byte offset relative to 0x3B6EA",
            "result_pointer_store": "0x006115CA",
        },
        "summary": {
            "pages": PAGE_COUNT,
            "active_entries": active_total,
            "distinct_records_referenced": len(referenced),
            "unused_record_count": RECORD_COUNT - len(referenced),
            "all_offsets_30byte_aligned": True,
            "maximum_record_index": max(referenced),
            "records_with_tail_matching_descriptor_bytes_4_13": tail_exact_matches,
        },
        "pages_detail": pages,
        "record_hashes_sha256": record_hashes,
        "interpretation_boundary": (
            "The audit proves the note-index lookup and relative record-pointer format. "
            "It does not identify the higher-level selector for the 23 map pages or prove "
            "that the lookup index itself is the MIDI note without tracing its producer. "
            "Thirty-byte record fields remain raw except for the later H8 copy offsets "
            "+0x13, +0x14, +0x16, +0x18 and +0x1A."
        ),
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\\n", encoding="utf-8")
    print(json.dumps(report["summary"], indent=2))
    print(f"Wrote {args.output}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
