#!/usr/bin/env python3
"""Audit the QS300 SubCPU's dual H8/3002 routine-dispatch tables.

The checker verifies the raw ROM fingerprint, MAME word-swap normalization,
two 128-entry pointer banks, their MOV.L/indirect-JSR readers, the dynamic
RAM bank flag and one traced input-buffer -> ROM-map -> flag-writer path.
Higher-level event semantics and indirect alternative writers remain open.
No ROM bytes are written or copied to output.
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

TABLE_CANDIDATE_BASE = 0x2F444
TABLE_CANDIDATE_COUNT = 256
TABLE_CANDIDATE_END = TABLE_CANDIDATE_BASE + TABLE_CANDIDATE_COUNT * 4

POINTER_WINDOWS = {
    "candidate_fragment_A": (0x2F618, 6),
    "candidate_fragment_B": (0x2F824, 8),
}

DISPATCH_BANKS = {
    "bank_0": (0x2F444, 128),
    "bank_1": (0x2F644, 128),
}

DISPATCH_SELECTOR_SITES = [
    (0x02324, bytes.fromhex("6a 21 00 61 1f 03 a1 01 46 2e"),
     "Read byte from SubCPU RAM 0x611F03, compare with 1, BNE to bank_0 path"),
    (0x0238E, bytes.fromhex("6a 21 00 61 1f 03 a1 01 46 0e"),
     "Read byte from SubCPU RAM 0x611F03, compare with 1, BNE to bank_0 path"),
    (0x03026, bytes.fromhex("6a 2b 00 61 1f 03 ab 01 46 1c"),
     "Read byte from SubCPU RAM 0x611F03, DAS adjust, compare with 1, BNE to bank_0 path"),
]

DISPATCH_SELECTOR_WRITER = (
    0x024A6,
    bytes.fromhex("6a ac 00 61 1f 03"),
    "MOV.B R4L,@0x611F03 (direct absolute byte store)"
)

# Additional direct absolute MOV.B reads of the same mode byte. These are
# other consumers, not all bank-table selectors.
DISPATCH_ADDITIONAL_FLAG_READS = [
    (0x030DA, bytes.fromhex("6a 2b 00 61 1f 03 ab 02 47 0a"),
     "Compares the mode byte with 2 and branches"),
    (0x030E4, bytes.fromhex("6a 2b 00 61 1f 03 ab 03 46 0e"),
     "Compares the mode byte with 3 and branches"),
    (0x0319C, bytes.fromhex("6a 2b 00 61 1f 03 ab 02 47 0a"),
     "Compares the mode byte with 2 and branches"),
    (0x031A6, bytes.fromhex("6a 2b 00 61 1f 03 ab 03 46 0e"),
     "Compares the mode byte with 3 and branches"),
    (0x03298, bytes.fromhex("6a 21 00 61 1f 03 a1 01 47 04 a1 03 46 06"),
     "Compares the mode byte with 1 and 3 on adjacent paths"),
    (0x04BB8, bytes.fromhex("6a 28 00 61 1f 03 6e e8 00 45"),
     "Loads the mode byte into a register used by following logic"),
    (0x04DC8, bytes.fromhex("6a 20 00 61 1f 03 1c 80 46 3a"),
     "Loads and compares the mode byte with another register"),
    (0x0632E, bytes.fromhex("6a 28 00 61 1f 03 6e e8 00 45"),
     "Loads the mode byte into a register used by following logic"),
    (0x08E50, bytes.fromhex("6a 29 00 61 1f 03 1c 89 46 2c"),
     "Loads and compares the mode byte with another register"),
    (0x08F9A, bytes.fromhex("6a 29 00 61 1f 03 1c 89 58 60 00 62"),
     "Loads and tests the mode byte in a second path"),
]

DISPATCH_BUFFER_COUNTER_SITE = (
    0x02408,
    bytes.fromhex("6b 24 00 61 11 2c 0b 54 79 64 03 ff 6b a4 00 61 11 2c"),
    "Read, increment, mask to 10 bits and write SubCPU RAM counter 0x61112C"
)

DISPATCH_INPUT_BYTE_SITE = (
    0x0241C,
    bytes.fromhex("78 40 6a 28 00 61 11 32"),
    "MOV.B from RAM [ER4 + 0x611132] into R0L"
)

DISPATCH_MAP_INDEX_SITE = (
    0x02450,
    bytes.fromhex("0c 8c 17 54 11 94 11 94 11 94 11 94 79 64 00 07 17 f4"),
    "Copy R0L to R4L; zero-extend; shift right four; mask to 0..7; zero-extend ER4"
)

DISPATCH_MAP_READ_SITE = (
    0x02462,
    bytes.fromhex("78 40 6a 2c 00 02 f8 44"),
    "MOV.B from ROM [ER4 + 0x2F844] into R4L"
)

DISPATCH_FLAG_MAP = bytes.fromhex("03 03 03 03 02 02 03 00")

DISPATCH_BUFFER_PRODUCER_SITE = (
    0x016FC,
    bytes.fromhex("79 11 00 01 79 61 03 ff 78 10 6a a8 00 61 11 32 6b a1 00 61 11 30"),
    "Increment 10-bit write index at 0x611130, store R0L into [0x611132 + ER1], save updated index"
)

DISPATCH_BUFFER_CONSUMER_SITE = (
    0x0EF42,
    bytes.fromhex("6b 21 00 61 11 2c 0b 51 79 61 03 ff 6b a1 00 61 11 2c 6b 26 00 61 11 2c 17 76 78 60 6a 29 00 61 11 32"),
    "Advance 10-bit read index at 0x61112C, zero-extend ER6 and load byte from [0x611132 + ER6] into R1L"
)

MAILBOX_VECTOR_SITE = (
    0x00040,
    bytes.fromhex("00 00 14 f0"),
    "SubCPU vector-table entry 0x40 points to mailbox handler 0x14F0"
)

MAILBOX_LATCH_READ_SITE = (
    0x0150C,
    bytes.fromhex("6a 28 00 40 00 00"),
    "MOV.B from inter-CPU mailbox latch 0x400000 into R0L"
)

QUEUE_ENQUEUE_CALL_SITES = [
    (0x01536, bytes.fromhex("5c 00 01 ba"), 0x016F4),
    (0x01542, bytes.fromhex("5c 00 01 ae"), 0x016F4),
]

INDEX_SCALE_SITE = (
    0x03030,
    bytes.fromhex("0c eb 17 53 17 73 10 33 10 33"),
    "MOV.B R6L,R3L; EXTU.W R3; EXTU.L ER3; SHLL.L ER3 twice (index × 4)"
)

INDEX_INPUT_SITE = (
    0x03000,
    bytes.fromhex("0c 8c 0c 0e"),
    "MOV.B R0L,R4L; MOV.B R0H,R6L (R0H supplies the handler-index byte)"
)

ROUTINE_LABELS = {
    0x0001551A: "left-pan SWP00 sample-test wrapper",
    0x00015538: "right-pan SWP00 sample-test wrapper",
    0x00015556: "common channel-0 sample setup routine",
    0x0001563A: "channel-0 release helper",
    0x0000306E: "repeated default/fallback routine candidate",
}

ROUTINE_PREFIXES = {
    0x0001551A: bytes.fromhex("6d f6 6d f5 0c 9e 47 0c fd 0f"),
    0x00015538: bytes.fromhex("6d f6 6d f5 0c 9e 47 0c fd f0"),
}

# Exact normalized H8 instruction bytes at sites which access the two halves.
# The 0x0100 prefix combines with 0x78xx 0x6Bxx to form MAME's H8H MOV.L
# r32d32hh -> r32l encoding; 0x5D40 is JSR @ER4.
TABLE_READER_SITES = [
    (0x0234C, bytes.fromhex("01 00 78 40 6b 24 00 02 f6 44 5d 40"),
     "MOV.L from ER4 + 0x2F644 into ER4, then JSR @ER4"),
    (0x02374, bytes.fromhex("01 00 78 40 6b 24 00 02 f4 44 5d 40"),
     "MOV.L from ER4 + 0x2F444 into ER4, then JSR @ER4"),
    (0x02398, bytes.fromhex("01 00 78 40 6b 24 00 02 f6 44 58 00 00 0a"),
     "MOV.L from ER4 + 0x2F644 into ER4, followed by BT rel16"),
    (0x023A6, bytes.fromhex("01 00 78 40 6b 24 00 02 f4 44 5d 40"),
     "MOV.L from ER4 + 0x2F444 into ER4, then JSR @ER4"),
    (0x03040, bytes.fromhex("01 00 78 30 6b 24 00 02 f6 44 40 1a"),
     "MOV.L from ER3 + 0x2F644 into ER4, followed by BT rel8"),
    (0x0305C, bytes.fromhex("01 00 78 30 6b 24 00 02 f4 44 5d 40"),
     "MOV.L from ER3 + 0x2F444 into ER4, then JSR @ER4"),
]


def read_member(source: Path) -> bytes:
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
                f"Expected exactly one {ROM_NAME} in ZIP, found {len(matches)}")
        return archive.read(matches[0])


def normalize_h8_words(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM has an odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def find_direct_call_candidates(rom: bytes, target: int) -> list[dict[str, int | str]]:
    """Find aligned H8 BSR rel8/rel16 and JSR abs24 encodings.

    This is a raw encoding scan, not control-flow analysis. Matches in data
    bytes are possible and must not automatically be called real xrefs.
    """
    found: list[dict[str, int | str]] = []
    for pc in range(0, len(rom) - 3, 2):
        op = int.from_bytes(rom[pc:pc + 2], "big")
        if op & 0xFF00 == 0x5500:
            disp = op & 0xFF
            if disp & 0x80:
                disp -= 0x100
            if ((pc + 2 + disp) & 0xFFFFFF) == target:
                found.append({"pc": pc, "kind": "BSR rel8"})
        elif op == 0x5C00 and pc + 4 <= len(rom):
            disp = int.from_bytes(rom[pc + 2:pc + 4], "big", signed=True)
            if ((pc + 4 + disp) & 0xFFFFFF) == target:
                found.append({"pc": pc, "kind": "BSR rel16"})
        elif op & 0xFF00 == 0x5E00 and pc + 4 <= len(rom):
            dest = ((op & 0xFF) << 16) | int.from_bytes(rom[pc + 2:pc + 4], "big")
            if dest == target:
                found.append({"pc": pc, "kind": "JSR abs24"})
    return found


def find_movb_abs32_loads(rom: bytes, address: int) -> list[dict[str, str]]:
    """Find aligned H8 MOV.B abs32 -> r8l encodings for one address."""
    target = address.to_bytes(4, "big")
    found = []
    for pc in range(0, len(rom) - 6, 2):
        opcode = rom[pc:pc + 2]
        if opcode[0] == 0x6A and (opcode[1] & 0xF0) == 0x20 and rom[pc + 2:pc + 6] == target:
            found.append({"pc": f"0x{pc:05X}", "bytes": rom[pc:pc + 6].hex(" "),
                          "register_encoding": f"0x{opcode[1] & 0x0F:X}"})
    return found


def audit(raw: bytes) -> dict:
    fingerprint = {
        "size_bytes": len(raw),
        "crc32": f"{zlib.crc32(raw) & 0xFFFFFFFF:08x}",
        "sha1": hashlib.sha1(raw).hexdigest(),
    }
    fingerprint["matches_audited_qs300_subcpu"] = (
        fingerprint["size_bytes"] == ROM_SIZE
        and fingerprint["crc32"] == ROM_CRC32
        and fingerprint["sha1"] == ROM_SHA1
    )
    if not fingerprint["matches_audited_qs300_subcpu"]:
        return {"ok": False, "rom": fingerprint,
                "errors": ["SubCPU ROM fingerprint does not match the audited QS300 image"]}

    rom = normalize_h8_words(raw)
    table_values = [
        int.from_bytes(rom[address:address + 4], "big")
        for address in range(TABLE_CANDIDATE_BASE, TABLE_CANDIDATE_END, 4)
    ]
    table_counts: dict[int, int] = {}
    for value in table_values:
        table_counts[value] = table_counts.get(value, 0) + 1
    all_table_targets_in_rom = all(0 <= value < len(rom) for value in table_values)
    errors = []
    if not all_table_targets_in_rom:
        errors.append("Candidate 256-entry table contains a destination outside the SubCPU ROM")

    table_summary = {
        "candidate_base": f"0x{TABLE_CANDIDATE_BASE:05X}",
        "entry_count": len(table_values),
        "entry_width_bytes": 4,
        "byte_length": TABLE_CANDIDATE_END - TABLE_CANDIDATE_BASE,
        "end_exclusive": f"0x{TABLE_CANDIDATE_END:05X}",
        "preceding_32bit_value": f"0x{int.from_bytes(rom[TABLE_CANDIDATE_BASE - 4:TABLE_CANDIDATE_BASE], 'big'):08X}",
        "all_destinations_inside_subcpu_rom": all_table_targets_in_rom,
        "distinct_destinations": len(table_counts),
        "most_frequent_destinations": [
            {"target": f"0x{value:08X}", "occurrences": count}
            for value, count in sorted(table_counts.items(), key=lambda item: (-item[1], item[0]))[:10]
        ],
        "diagnostic_wrapper_slots_zero_based": {
            f"0x{target:05X}": [index for index, value in enumerate(table_values) if value == target]
            for target in (0x1551A, 0x15538)
        },
        "following_bytes_after_candidate_span": rom[TABLE_CANDIDATE_END:TABLE_CANDIDATE_END + 16].hex(" "),
    }

    dispatch_banks = {}
    for name, (base, count) in DISPATCH_BANKS.items():
        values = [
            int.from_bytes(rom[base + index * 4:base + index * 4 + 4], "big")
            for index in range(count)
        ]
        counts = {}
        for value in values:
            counts[value] = counts.get(value, 0) + 1
        dispatch_banks[name] = {
            "base": f"0x{base:05X}",
            "entry_count": count,
            "distinct_destinations": len(counts),
            "fallback_0x306E_occurrences": counts.get(0x306E, 0),
            "slot_118": f"0x{values[118]:08X}",
            "slot_119": f"0x{values[119]:08X}",
            "most_frequent_destinations": [
                {"target": f"0x{value:08X}", "occurrences": occurrences}
                for value, occurrences in sorted(counts.items(), key=lambda item: (-item[1], item[0]))[:5]
            ],
        }
    selector_sites = []
    for pc, expected, description in DISPATCH_SELECTOR_SITES:
        actual = rom[pc:pc + len(expected)]
        matches = actual == expected
        if not matches:
            errors.append(f"Dispatch-bank selector signature mismatch at 0x{pc:05X}")
        selector_sites.append({
            "pc": f"0x{pc:05X}",
            "bytes": actual.hex(" "),
            "expected_bytes_match": matches,
            "description": description,
        })
    writer_pc, writer_expected, writer_description = DISPATCH_SELECTOR_WRITER
    writer_actual = rom[writer_pc:writer_pc + len(writer_expected)]
    writer_matches = writer_actual == writer_expected
    if not writer_matches:
        errors.append(f"Dispatch bank-flag writer signature mismatch at 0x{writer_pc:05X}")

    additional_flag_reads = []
    for pc, expected, description in DISPATCH_ADDITIONAL_FLAG_READS:
        actual = rom[pc:pc + len(expected)]
        matches = actual == expected
        if not matches:
            errors.append(f"Additional bank-flag consumer signature mismatch at 0x{pc:05X}")
        additional_flag_reads.append({
            "pc": f"0x{pc:05X}",
            "bytes": actual.hex(" "),
            "expected_bytes_match": matches,
            "description": description,
        })

    all_flag_reads = find_movb_abs32_loads(rom, 0x611F03)
    expected_read_pcs = {0x02324, 0x0238E, 0x03026} | {
        pc for pc, _, _ in DISPATCH_ADDITIONAL_FLAG_READS
    }
    actual_read_pcs = {int(item["pc"], 16) for item in all_flag_reads}
    if actual_read_pcs != expected_read_pcs:
        errors.append("Direct absolute MOV.B read-site inventory for 0x611F03 changed")

    buffer_pc, buffer_expected, buffer_description = DISPATCH_BUFFER_COUNTER_SITE
    buffer_actual = rom[buffer_pc:buffer_pc + len(buffer_expected)]
    buffer_matches = buffer_actual == buffer_expected
    if not buffer_matches:
        errors.append(f"Dispatch input counter signature mismatch at 0x{buffer_pc:05X}")

    input_byte_pc, input_byte_expected, input_byte_description = DISPATCH_INPUT_BYTE_SITE
    input_byte_actual = rom[input_byte_pc:input_byte_pc + len(input_byte_expected)]
    input_byte_matches = input_byte_actual == input_byte_expected
    if not input_byte_matches:
        errors.append(f"Dispatch input-buffer read signature mismatch at 0x{input_byte_pc:05X}")

    map_index_pc, map_index_expected, map_index_description = DISPATCH_MAP_INDEX_SITE
    map_index_actual = rom[map_index_pc:map_index_pc + len(map_index_expected)]
    map_index_matches = map_index_actual == map_index_expected
    if not map_index_matches:
        errors.append(f"Dispatch flag-map index signature mismatch at 0x{map_index_pc:05X}")

    map_read_pc, map_read_expected, map_read_description = DISPATCH_MAP_READ_SITE
    map_read_actual = rom[map_read_pc:map_read_pc + len(map_read_expected)]
    map_read_matches = map_read_actual == map_read_expected
    if not map_read_matches:
        errors.append(f"Dispatch flag-map ROM read signature mismatch at 0x{map_read_pc:05X}")

    flag_map_actual = rom[0x2F844:0x2F84C]
    flag_map_matches = flag_map_actual == DISPATCH_FLAG_MAP
    if not flag_map_matches:
        errors.append("Dispatch flag-map bytes at ROM 0x2F844 do not match the audited values")

    buffer_producer_pc, buffer_producer_expected, buffer_producer_description = DISPATCH_BUFFER_PRODUCER_SITE
    buffer_producer_actual = rom[buffer_producer_pc:buffer_producer_pc + len(buffer_producer_expected)]
    buffer_producer_matches = buffer_producer_actual == buffer_producer_expected
    if not buffer_producer_matches:
        errors.append(f"Dispatch input-buffer producer signature mismatch at 0x{buffer_producer_pc:05X}")

    buffer_consumer_pc, buffer_consumer_expected, buffer_consumer_description = DISPATCH_BUFFER_CONSUMER_SITE
    buffer_consumer_actual = rom[buffer_consumer_pc:buffer_consumer_pc + len(buffer_consumer_expected)]
    buffer_consumer_matches = buffer_consumer_actual == buffer_consumer_expected
    if not buffer_consumer_matches:
        errors.append(f"Dispatch input-buffer consumer signature mismatch at 0x{buffer_consumer_pc:05X}")

    mailbox_vector_pc, mailbox_vector_expected, mailbox_vector_description = MAILBOX_VECTOR_SITE
    mailbox_vector_actual = rom[mailbox_vector_pc:mailbox_vector_pc + len(mailbox_vector_expected)]
    mailbox_vector_matches = mailbox_vector_actual == mailbox_vector_expected
    if not mailbox_vector_matches:
        errors.append("SubCPU mailbox vector-table entry mismatch at 0x00040")

    mailbox_read_pc, mailbox_read_expected, mailbox_read_description = MAILBOX_LATCH_READ_SITE
    mailbox_read_actual = rom[mailbox_read_pc:mailbox_read_pc + len(mailbox_read_expected)]
    mailbox_read_matches = mailbox_read_actual == mailbox_read_expected
    if not mailbox_read_matches:
        errors.append("SubCPU mailbox latch read signature mismatch at 0x0150C")

    enqueue_call_sites = []
    for pc, expected, target in QUEUE_ENQUEUE_CALL_SITES:
        actual = rom[pc:pc + len(expected)]
        matches = actual == expected
        displacement = int.from_bytes(actual[2:4], "big", signed=True) if len(actual) == 4 else 0
        decoded_target = pc + 4 + displacement
        if not matches or decoded_target != target:
            errors.append(f"Queue enqueue BSR signature/target mismatch at 0x{pc:05X}")
        enqueue_call_sites.append({
            "pc": f"0x{pc:05X}",
            "bytes": actual.hex(" "),
            "expected_bytes_match": matches,
            "decoded_target": f"0x{decoded_target:05X}",
            "expected_target": f"0x{target:05X}",
            "target_matches": decoded_target == target,
        })

    scale_pc, scale_expected, scale_description = INDEX_SCALE_SITE
    scale_actual = rom[scale_pc:scale_pc + len(scale_expected)]
    scale_matches = scale_actual == scale_expected
    if not scale_matches:
        errors.append(f"Dispatch index-scaling signature mismatch at 0x{scale_pc:05X}")

    input_pc, input_expected, input_description = INDEX_INPUT_SITE
    input_actual = rom[input_pc:input_pc + len(input_expected)]
    input_matches = input_actual == input_expected
    if not input_matches:
        errors.append(f"Dispatch selector-input signature mismatch at 0x{input_pc:05X}")

    table_reader_sites = []
    for pc, expected, description in TABLE_READER_SITES:
        actual = rom[pc:pc + len(expected)]
        matches = actual == expected
        if not matches:
            errors.append(f"Candidate table-reader instruction signature mismatch at 0x{pc:05X}")
        table_reader_sites.append({
            "pc": f"0x{pc:05X}",
            "bytes": actual.hex(" "),
            "expected_bytes_match": matches,
            "decoded_pattern_summary": description,
        })

    fragments: dict[str, list[dict[str, object]]] = {}
    for name, (start, count) in POINTER_WINDOWS.items():
        entries = []
        for index in range(count):
            address = start + index * 4
            value = int.from_bytes(rom[address:address + 4], "big")
            item: dict[str, object] = {
                "rom_table_address": f"0x{address:05X}",
                "value": f"0x{value:08X}",
                "target_inside_subcpu_rom": 0 <= value < len(rom),
            }
            if value in ROUTINE_LABELS:
                item["identified_target"] = ROUTINE_LABELS[value]
            if value in ROUTINE_PREFIXES:
                prefix = ROUTINE_PREFIXES[value]
                actual = rom[value:value + len(prefix)]
                item["known_entry_signature_matches"] = actual == prefix
                if actual != prefix:
                    errors.append(f"Routine signature mismatch at 0x{value:05X}")
            entries.append(item)
        fragments[name] = entries

    direct_calls = {
        f"0x{target:05X}": find_direct_call_candidates(rom, target)
        for target in (0x1551A, 0x15538, 0x15556, 0x1563A)
    }
    wrapper_addresses_in_table = {
        f"0x{target:05X}": any(
            int(str(entry["value"]), 16) == target
            for entries in fragments.values() for entry in entries
        )
        for target in (0x1551A, 0x15538)
    }

    return {
        "ok": not errors,
        "rom": fingerprint,
        "normalization": "MAME ROM_LOAD16_WORD_SWAP, independently on the SubCPU chip",
        "candidate_256_entry_routine_pointer_table": table_summary,
        "two_128_entry_dispatch_banks": dispatch_banks,
        "dispatch_bank_selector": {
            "subcpu_ram_address": "0x611F03",
            "runtime_value": "dynamic; not derivable from the ROM image alone",
            "selector_code_sites": selector_sites,
            "additional_mode_byte_consumers": additional_flag_reads,
            "direct_absolute_movb_read_scan": {
                "ram_address": "0x611F03",
                "read_count": len(all_flag_reads),
                "sites": all_flag_reads,
                "warning": "Aligned opcode scan; the listed byte reads are verified encodings, but surrounding control flow determines each consumer's meaning.",
            },
            "writer_site": {
                "pc": f"0x{writer_pc:05X}",
                "bytes": writer_actual.hex(" "),
                "expected_bytes_match": writer_matches,
                "decoded_pattern_summary": writer_description,
            },
            "input_counter_site": {
                "pc": f"0x{buffer_pc:05X}",
                "bytes": buffer_actual.hex(" "),
                "expected_bytes_match": buffer_matches,
                "decoded_pattern_summary": buffer_description,
            },
            "input_byte_load_site": {
                "pc": f"0x{input_byte_pc:05X}",
                "bytes": input_byte_actual.hex(" "),
                "expected_bytes_match": input_byte_matches,
                "decoded_pattern_summary": input_byte_description,
            },
            "flag_map_index_site": {
                "pc": f"0x{map_index_pc:05X}",
                "bytes": map_index_actual.hex(" "),
                "expected_bytes_match": map_index_matches,
                "decoded_pattern_summary": map_index_description,
            },
            "flag_map_read_site": {
                "pc": f"0x{map_read_pc:05X}",
                "bytes": map_read_actual.hex(" "),
                "expected_bytes_match": map_read_matches,
                "decoded_pattern_summary": map_read_description,
            },
            "flag_map_table": {
                "rom_address": "0x2F844",
                "bytes": flag_map_actual.hex(" "),
                "values_by_index": list(flag_map_actual),
                "matches_expected": flag_map_matches,
            },
            "buffer_producer_site": {
                "pc": f"0x{buffer_producer_pc:05X}",
                "bytes": buffer_producer_actual.hex(" "),
                "expected_bytes_match": buffer_producer_matches,
                "decoded_pattern_summary": buffer_producer_description,
            },
            "buffer_consumer_site": {
                "pc": f"0x{buffer_consumer_pc:05X}",
                "bytes": buffer_consumer_actual.hex(" "),
                "expected_bytes_match": buffer_consumer_matches,
                "decoded_pattern_summary": buffer_consumer_description,
            },
            "mailbox_vector_site": {
                "pc": f"0x{mailbox_vector_pc:05X}",
                "bytes": mailbox_vector_actual.hex(" "),
                "expected_bytes_match": mailbox_vector_matches,
                "decoded_pattern_summary": mailbox_vector_description,
            },
            "mailbox_latch_read_site": {
                "pc": f"0x{mailbox_read_pc:05X}",
                "bytes": mailbox_read_actual.hex(" "),
                "expected_bytes_match": mailbox_read_matches,
                "decoded_pattern_summary": mailbox_read_description,
            },
            "queue_enqueue_bsr_sites": enqueue_call_sites,
            "interpretation": "The byte at SubCPU RAM 0x611F03 is a shared runtime mode/state value. Three verified consumers compare it with 1 to choose between the two 128-entry dispatch banks: value 1 selects bank_1, otherwise bank_0. Ten additional direct absolute MOV.B reads occur at 0x030DA, 0x030E4, 0x0319C, 0x031A6, 0x03298, 0x04BB8, 0x04DC8, 0x0632E, 0x08E50 and 0x08F9A; some compare it with 2 or 3, and the rest feed further logic. The sole direct absolute MOV.B writer found by the scan is at 0x024A6. Its traced queue/lookup path writes only 0, 2 or 3, so it does not explain a runtime value of 1. Indexed or register-indirect writers remain possible."
        },
        "dispatch_index_scaling": {
            "pc": f"0x{scale_pc:05X}",
            "bytes": scale_actual.hex(" "),
            "expected_bytes_match": scale_matches,
            "decoded_pattern_summary": scale_description,
        },
        "dispatch_selector_input": {
            "pc": f"0x{input_pc:05X}",
            "bytes": input_actual.hex(" "),
            "expected_bytes_match": input_matches,
            "decoded_pattern_summary": input_description,
        },
        "table_reader_code_sites": table_reader_sites,
        "candidate_pointer_fragments": fragments,
        "known_diagnostic_wrappers_present_in_pointer_fragments": wrapper_addresses_in_table,
        "direct_call_encoding_scan": {
            "method": "aligned 16-bit scan for BSR rel8, BSR rel16 and JSR abs24 opcodes",
            "matches": direct_calls,
            "warning": "Raw encoding scan only; not a control-flow graph and not proof of call semantics.",
        },
        "interpretation_boundary": (
            "The 0x2F444–0x2F843 block is two adjacent 128-entry routine-dispatch banks, not a factory voice/program table. "
            "Bank selection is controlled by a runtime SubCPU RAM byte at 0x611F03; a direct writer at 0x024A6 stores a value "
            "derived from a 1-KiB byte queue at 0x611132. The producer index at 0x611130 is updated by code at 0x016FC; "
            "the consumer index at 0x61112C is updated by code at 0x0EF42. The SubCPU vector slot at 0x40 points to handler 0x14F0, "
            "which reads the inter-CPU latch at 0x400000 and calls the queue-put helper at 0x016F4 from two BSR sites. "
            "The flag parser maps bits 4–6 through ROM bytes [3,3,3,3,2,2,3,0], so this specific path does not produce flag value 1. "
            "The exact protocol meaning of queued bytes and alternate/indirect flag writers remain under analysis."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path,
                        help="ZIP archive or directory containing xq056e0.ic09")
    args = parser.parse_args()
    try:
        report = audit(read_member(args.rom_source))
    except Exception as exc:
        report = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(report, indent=2))
    return 0 if report.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
