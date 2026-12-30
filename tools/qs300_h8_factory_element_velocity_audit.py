#!/usr/bin/env python3
"""Audit H8 factory-Element PEG/FEG and velocity-curve code windows.

This read-only audit fingerprints the QS300 SubCPU image, verifies the
Element-builder call sites, and checks ROM instructions that consume the
factory Element velocity-sensitivity fields. It does not claim that the
intermediate H8 work fields have all been mapped to SWP00 channel registers.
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

# (label, start, end, expected SHA-1)
CODE_WINDOWS = [
    ("factory Element setup and PEG calls", 0x0537C, 0x054C6,
     "fdc43b586a1008a5f0da6761108a7207efe02c0d"),
    ("PEG key/rate/level sensitivity", 0x055B2, 0x0563C,
     "5a86b77b0c0f8e87ee248940f4e5974be9cce886"),
    ("PEG velocity level sensitivity", 0x05694, 0x056DE,
     "d7c1b262c141ef4673de1762c6f016235103791c"),
    ("FEG velocity rate sensitivity", 0x058F2, 0x05934,
     "b7d699650555f04faaadcc40450e62818f5e6dea"),
    ("FEG velocity level sensitivity", 0x059F2, 0x05AD4,
     "d2f6133899ad51447b209b02b4b060c3c3dfb9de"),
    ("velocity curve and filter velocity sensitivity", 0x05CF0, 0x05E16,
     "ddc4a7c18f5975fe72eca7ecccc94119e285806b"),
    ("PartState/expanded-object velocity normalization", 0x05FC0, 0x06028,
     "b4a9322f2f852d54e5680eec3acc1c8bc913ed2a"),
    ("PartState velocity normalization", 0x06468, 0x064B8,
     "764fc0386c86426c2a3d575299ecf6704d360928"),
    ("factory voice slot allocation and 0x9A runtime stride", 0x087AC, 0x0881A,
     "c0ed3584f2a5573b875ee59ba09b9ac12e7d49cd"),
    ("Element Switch builds four element-indexed context pointers", 0x065F2, 0x06776,
     "22ef564906fe9745de1840e4fadbdece569da061"),
    ("four element-context pointers map to active SWP00 slots", 0x0A214, 0x0A35C,
     "055543ddcdee8e1a47fc0a07e0a1fb15afcb1d9a"),
    ("four per-element context pointers and voice-init calls", 0x08546, 0x0870E,
     "6d06763c2d5bbc5691d50d17858b10daba35c473"),
    ("factory voice runtime initialization and B81C call", 0x06296, 0x063C2,
     "e8b027adadde8a2ece0f65b751fa28eca5e2463c"),
    ("factory voice Element setup orchestrator", 0x0B81C, 0x0B8BA,
     "d79c19ef56e46fa7ac8835646d6c7ec00545b6af"),
    ("AEG key scaling and release builder call", 0x0BC08, 0x0BCAC,
     "f9179da29476305429ee6a00f13401d310e9828e"),
    ("AEG key-on-delay word and delayed AWM2 release update", 0x0BCAE, 0x0BCDE,
     "ad6a0c984ff10660cecffff00d9133e456cb4734"),
    ("factory AEG attack/decay/release setup", 0x11BAC, 0x11C16,
     "ca37e770338be017abd9287f36a53335ae01ffc9"),
    ("AEG release rate to runtime byte 0x8A", 0x11F70, 0x11FE2,
     "45da739a805cc6e48aa937982b23feb84e5cb0f5"),
    ("voice pool update dispatcher and updater call", 0x0A83C, 0x0A91C,
     "7ff0eb2758506408f19dc166ec8a8c4467fdefb5"),
    ("SWP00 AEG release register writer", 0x09D2A, 0x09DBC,
     "ae11a6c4e98624e50bed4211cb53f81e729ccd43"),
    ("Part context initial AEG selector", 0x129D4, 0x12A40,
     "19cc94e9c4d5e4f52bcf0d7cf108061738cfd9e8"),
]

# Direct H8 BSR rel16 calls from the factory Element setup block.
CALLS = [
    (0x053E8, bytes.fromhex("5c 00 01 c6"), 0x055B2, "PEG rate key scaling"),
    (0x053F0, bytes.fromhex("5c 00 02 04"), 0x055F8, "PEG velocity rate sensitivity"),
    (0x053F8, bytes.fromhex("5c 00 02 98"), 0x05694, "PEG velocity level sensitivity"),
]

# Runtime call-graph edges. Encodings are checked as well as computed targets.
# kind is one of absolute-24, relative-16, or relative-8.
DIRECT_CALLS = [
    (0x085CA, "5c 00 01 de", 0x087AC, "relative-16", "Element context at 0x6115A2 to slot initializer"),
    (0x08630, "5c 00 01 78", 0x087AC, "relative-16", "Element context at 0x6115A6 to slot initializer"),
    (0x08696, "5c 00 01 12", 0x087AC, "relative-16", "Element context at 0x6115AA to slot initializer"),
    (0x086FC, "5c 00 00 ac", 0x087AC, "relative-16", "Element context at 0x6115AE to slot initializer"),
    (0x087E0, "5e 00 62 96", 0x06296, "absolute-24", "slot allocation to runtime initializer"),
    (0x06376, "5e 00 b8 1c", 0x0B81C, "absolute-24", "runtime initializer to factory Element setup"),
    (0x0B87C, "5c 00 03 88", 0x0BC08, "relative-16", "Element setup to AEG key scaling"),
    (0x0B886, "5c 00 04 24", 0x0BCAE, "relative-16", "Element setup to key-on-delay update gate"),
    (0x0BC9E, "5e 01 1b ac", 0x11BAC, "absolute-24", "AEG key scaling to rate/level setup"),
    (0x11C0C, "5c 00 03 60", 0x11F70, "relative-16", "factory Release Rate helper"),
    (0x0A8C4, "5e 00 9d 2a", 0x09D2A, "absolute-24", "voice-pool refresh to AWM2 register updater"),
    (0x09D30, "55 1a", 0x09D4C, "relative-8", "AWM2 updater to release-gate handler"),
]

# Exact byte anchors. Explanations describe only what the instructions prove.
ANCHORS = [
    (0x055C0, "6e 68 00 16", "reads Element +0x16 (PEG rate scaling)"),
    (0x055D0, "6e 69 00 17", "reads Element +0x17 (PEG scaling center)"),
    (0x055D8, "6a 29 00 61 15 64", "uses normalized MIDI key at RAM 0x611564"),
    (0x055E8, "6e c9 00 56", "stores a derived byte at runtime Element +0x56"),
    (0x055FE, "6e 18 00 15", "reads Element +0x15 (PEG rate velocity sensitivity)"),
    (0x05612, "6a 29 00 61 15 65", "uses velocity at RAM 0x611565"),
    (0x05632, "6e d0 00 57", "stores a derived byte at runtime Element +0x57"),
    (0x0569A, "6e 18 00 14", "reads Element +0x14 (PEG depth velocity sensitivity)"),
    (0x056AE, "6a 29 00 61 15 65", "uses velocity at RAM 0x611565"),
    (0x056D4, "6e d0 00 58", "stores a derived byte at runtime Element +0x58"),
    (0x058F4, "6e 18 00 2d", "reads Element +0x2D (FEG rate velocity sensitivity)"),
    (0x05908, "6a 29 00 61 15 65", "uses velocity at RAM 0x611565"),
    (0x05926, "6e d0 00 5b", "stores a derived byte at runtime Element +0x5B"),
    (0x05A0A, "6e 69 00 06", "selects a path using Element +0x06"),
    (0x05A1E, "6e 69 00 2c", "reads Element +0x2C (FEG depth velocity sensitivity)"),
    (0x05AC2, "6e ae 00 2e", "stores a derived word at the output object +0x2E"),
    (0x05D72, "6a 2d 00 61 15 65", "loads normalized velocity from RAM 0x611565"),
    (0x05D8A, "6e 38 00 22", "reads Element +0x22 (filter velocity sensitivity)"),
    (0x05DB2, "6e 35 00 42", "reads Element +0x42 (velocity curve selector)"),
    (0x05DD2, "6e ed 00 51", "stores a derived byte at runtime Element +0x51"),
    (0x05FCE, "6e 68 00 e3", "tests selected PartState +0xE3"),
    (0x05FD6, "01 00 6b 21 00 60 fd ae", "loads expanded object pointer 0x60FDAE"),
    (0x05FDE, "6e 18 00 0d", "expanded object velocity depth at +0x0D"),
    (0x05FE2, "6e 19 00 0e", "expanded object velocity offset at +0x0E"),
    (0x05FEA, "6e 68 00 0c", "ordinary PartState velocity depth at +0x0C"),
    (0x05FF2, "6a 2d 00 61 15 65", "loads velocity from RAM 0x611565"),
    (0x06022, "6a ad 00 61 15 65", "writes normalized velocity to RAM 0x611565"),
    (0x06482, "6e 69 00 0c", "PartState velocity depth at +0x0C"),
    (0x06490, "6e 69 00 0d", "PartState velocity offset at +0x0D"),
    (0x064B2, "6a a8 00 61 15 65", "writes normalized velocity to RAM 0x611565"),
    (0x087C0, "79 06 00 9a", "allocates each runtime voice slot with stride 0x9A"),
    (0x087C8, "7a 16 00 60 fd ca", "uses runtime voice-slot pool at 0x60FDCA"),
    (0x0B828, "0f 86", "factory Element builder receives the runtime slot"),
    (0x0B82A, "0f 94", "factory Element builder receives the factory Element"),
    (0x0B82C, "01 00 6f 75 00 10", "factory Element builder receives PartState/context pointer"),
    (0x0BC14, "6a 29 00 61 15 64", "AEG key scaling reads normalized MIDI key"),
    (0x0BC1C, "6e 58 00 45", "AEG key scaling reads Element +0x45"),
    (0x0BC24, "6e 58 00 44", "AEG key scaling reads Element +0x44"),
    (0x0BC38, "6e e0 00 4b", "stores AEG key-scaling result at runtime +0x4B"),
    (0x0BC9E, "5e 01 1b ac", "calls factory AEG rate setup at 0x11BAC"),
    (0x11BD8, "6e 49 00 47", "AEG setup reads Element attack rate +0x47"),
    (0x11BE2, "6e 48 00 48", "AEG setup reads Element decay-1 rate +0x48"),
    (0x11BF2, "6e 48 00 49", "AEG setup reads Element decay-2 rate +0x49"),
    (0x11C02, "6e 4c 00 4a", "AEG setup reads Element release rate +0x4A"),
    (0x11C0C, "5c 00 03 60", "calls the derived AEG release-rate helper"),
    (0x11F78, "6e 19 00 1c", "release helper reads PartState/context +0x1C"),
    (0x11FA0, "6e 09 00 3f", "release helper reads runtime context index +0x3F"),
    (0x11FAA, "78 10 6a 29 00 03 a3 02", "release helper reads conversion table 0x3A302"),
    (0x11FBA, "6e 09 00 4b", "release helper adds AEG key scaling from runtime +0x4B"),
    (0x11FD4, "6e 8d 00 8a", "stores derived AEG release byte at runtime +0x8A"),
    (0x0BC14, "6a 29 00 61 15 64", "loads normalized MIDI key for AEG rate scaling"),
    (0x0BC1C, "6e 58 00 45", "loads Element AEG rate-scaling center +0x45"),
    (0x0BC22, "19 01", "subtracts Element rate-scaling center from normalized key"),
    (0x0BC24, "6e 58 00 44", "loads Element AEG rate scaling +0x44"),
    (0x0BC2A, "79 30 00 40", "centers AEG rate scaling around 0x40"),
    (0x0BC2E, "10 10", "shifts the centered AEG rate-scaling factor left four bits"),
    (0x0BC36, "52 10", "multiplies the key distance and centered AEG rate-scaling factor"),
    (0x0BC38, "6e e0 00 4b", "stores the AEG key-scaling high byte at runtime +0x4B"),
    (0x0BCAE, "6e 19 00 46", "reads factory Element AEG key-on delay +0x46"),
    (0x0BCBA, "78 10 6b 21 00 03 a0 3c", "looks up delay table 0x3A03C"),
    (0x0BCC2, "6f 81 00 86", "stores the table-derived 16-bit key-on-delay word at runtime +0x86"),
    (0x0BCC6, "f9 ff", "sets runtime +0x43 while a key-on-delay word is present"),
    (0x0BCCC, "6a 29 00 61 1d 7f", "loads the global key-on-delay pending count"),
    (0x09D60, "6f 09 00 86", "loads the runtime key-on-delay word as a 16-bit value"),
    (0x09D64, "47 16", "skips directly to release write only when the delay word is zero"),
    (0x09D66, "6f 81 00 86", "clears a nonzero key-on-delay word"),
    (0x09D6A, "6a 29 00 61 1d 7f", "loads global pending count before delaying the AWM2 update"),
    (0x09D70, "1a 09", "decrements global pending count when the per-slot delay word is consumed"),
    (0x0A8C4, "5e 00 9d 2a", "voice-pool update loop calls the AWM2 updater"),
    (0x09D96, "6e 0d 00 8a", "AWM2 updater reads actual release byte from runtime +0x8A"),
    (0x09D9C, "6a ad 00 61 1f b3", "mirrors release speed byte to H8 shadow RAM 0x611FB3"),
    (0x09DA2, "6e 9d 05 00", "writes decay-speed/release register at channel offset 0x500"),
    (0x09DA6, "fd ff", "sets decay target to 0xFF"),
    (0x09DAE, "6e 9d 05 01", "writes decay-target register at channel offset 0x501"),
    (0x129F4, "6e 1d 00 03", "initial AEG selector reads PartState/context +0x03"),
    (0x129FC, "78 50 6a 28 00 03 a6 6a", "initial AEG selector reads context table 0x3A66A"),
    (0x12A08, "78 50 6a 28 00 03 a6 ea", "initial AEG selector reads runtime-index table 0x3A6EA"),
    (0x12A10, "6e e8 00 3f", "stores AEG release conversion index at runtime +0x3F"),
    (0x12A2C, "6e e8 00 3f", "sets fallback AEG release conversion index at runtime +0x3F"),
    (0x065F2, "01 00 6b a0 00 61 15 ae", "clears Element 4 context pointer before rebuilding Element Switch"),
    (0x065FA, "01 00 6b a0 00 61 15 aa", "clears Element 3 context pointer before rebuilding Element Switch"),
    (0x06602, "01 00 6b a0 00 61 15 a6", "clears Element 2 context pointer before rebuilding Element Switch"),
    (0x0660A, "01 00 6b a0 00 61 15 a2", "clears Element 1 context pointer before rebuilding Element Switch"),
    (0x0662E, "01 00 6b a0 00 61 15 ae", "Element Switch bit 3 creates Element 4 pointer at source +0x12D"),
    (0x0668A, "01 00 6b a0 00 61 15 aa", "Element Switch bit 2 creates Element 3 pointer at source +0x0DD"),
    (0x066E6, "01 00 6b a0 00 61 15 a6", "Element Switch bit 1 creates Element 2 pointer at source +0x08D"),
    (0x06742, "01 00 6b a0 00 61 15 a2", "Element Switch bit 0 creates Element 1 pointer at source +0x03D"),
    (0x0A214, "01 00 6b 20 00 61 15 a2", "active slot builder reads Element 1 context pointer"),
    (0x0A278, "01 00 6b 20 00 61 15 a6", "active slot builder reads Element 2 context pointer"),
    (0x0A28A, "01 00 6b 20 00 61 15 aa", "active slot builder reads Element 3 context pointer"),
    (0x0A2E6, "01 00 6b 20 00 61 15 ae", "active slot builder reads Element 4 context pointer"),
    (0x0A34A, "79 08 00 9a", "active slot builder multiplies the slot ordinal by runtime stride 0x9A"),
    (0x0A350, "7a 10 00 60 fd ca", "active slot builder forms runtime base 0x60FDCA plus ordinal * 0x9A"),
    (0x085B0, "01 00 6b 21 00 61 15 a2", "loads first per-element context pointer from RAM 0x6115A2"),
    (0x085C2, "01 00 6b 20 00 61 15 a2", "passes first per-element context pointer to slot initializer"),
    (0x085D4, "01 00 6b 21 00 61 15 a6", "loads second per-element context pointer from RAM 0x6115A6"),
    (0x08628, "01 00 6b 20 00 61 15 a6", "passes second per-element context pointer to slot initializer"),
    (0x0863A, "01 00 6b 21 00 61 15 aa", "loads third per-element context pointer from RAM 0x6115AA"),
    (0x0868E, "01 00 6b 20 00 61 15 aa", "passes third per-element context pointer to slot initializer"),
    (0x086A0, "01 00 6b 21 00 61 15 ae", "loads fourth per-element context pointer from RAM 0x6115AE"),
    (0x086F4, "01 00 6b 20 00 61 15 ae", "passes fourth per-element context pointer to slot initializer"),
    (0x062FE, "01 00 6f e4 00 06", "stores the selected Element context pointer at runtime slot +0x06"),
    (0x0A892, "79 06 00 9a", "loads 0x9A runtime slot stride in the active-slot dispatcher"),
    (0x0A896, "01 c0 52 c6", "multiplies active slot ID by the 0x9A stride"),
    (0x0A89A, "7a 16 00 60 fd ca", "forms runtime slot address from 0x60FDCA plus slot ID times 0x9A"),
    (0x0A8C0, "0d c1", "passes the same runtime slot ID as the release updater channel index"),
    (0x0A8C2, "0f e0", "passes the matching runtime slot pointer to the release updater"),
    (0x09D7C, "0d d1", "restores the runtime slot ID for SWP00 channel addressing"),
    (0x09D8A, "0d d1", "restores the same slot ID before channel-address calculation"),
    (0x09D8C, "10 11", "doubles slot ID because SWP00 channel blocks use two-byte stride"),
    (0x09D90, "7a 11 00 20 00 00", "forms SWP00 channel base 0x200000 plus two times slot ID"),
    (0x129DE, "6e 68 00 4a", "AEG selector requires runtime slot +0x4A to be zero"),
    (0x129E4, "6a 28 00 61 15 e6", "AEG selector also requires global RAM flag 0x6115E6"),
    (0x129EC, "6e 18 00 01", "AEG selector checks context byte +0x01"),
    (0x129F0, "a8 40", "AEG selector rejects context +0x01 values at or above 0x40"),
    (0x129F4, "6e 1d 00 03", "AEG selector table index comes from the Element context +0x03"),
    (0x12A14, "78 50 6a 28 00 03 a7 6a", "third selector table at 0x3A76A updates global RAM 0x6115E7"),
    (0x09DA2, "6e 9d 05 00", "writes per-voice release value to channel register offset 0x500"),
    (0x09DAE, "6e 9d 05 01", "writes release target 0xFF to channel register offset 0x501"),
]


# ROM lookup tables used by the per-voice AEG Release builder and selector.
# Hashes cover the exact normalized byte spans, not an inferred interpretation.
LOOKUP_TABLES = [
    ("AEG release-rate conversion", 0x3A302, 0x3A342,
     "613783e5cdac0b8f130b6cd0f68667064bf457d0"),
    ("AEG selector class", 0x3A66A, 0x3A6EA,
     "9a4cdcf64aea3e39cb3a9e5f026f4ba745c3a679"),
    ("AEG selector index", 0x3A6EA, 0x3A76A,
     "7df5bb296876d89f89ebcf2d96cfdce02256b891"),
    ("AEG selector global correction", 0x3A76A, 0x3A7EA,
     "7db502a692e0047d42c88d5a741d408ef0dde8bf"),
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
                f"Expected exactly one {ROM_NAME} in archive, found {len(matches)}")
        return archive.read(matches[0])


def normalize_h8_words(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM has odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def audit(source: Path) -> dict:
    errors: list[str] = []
    raw = read_member(source)
    raw_crc = f"{zlib.crc32(raw) & 0xffffffff:08x}"
    raw_sha1 = hashlib.sha1(raw).hexdigest()
    raw_ok = (len(raw) == ROM_SIZE and raw_crc == ROM_CRC32
              and raw_sha1 == ROM_SHA1)
    if not raw_ok:
        errors.append("Raw SubCPU ROM does not match the audited QS300 chip fingerprint")

    rom = normalize_h8_words(raw)
    normalized_sha256 = hashlib.sha256(rom).hexdigest()
    normalized_ok = normalized_sha256 == NORMALIZED_SHA256
    if not normalized_ok:
        errors.append("Normalized SubCPU ROM SHA-256 mismatch")

    windows = []
    for label, start, end, expected in CODE_WINDOWS:
        code = rom[start:end]
        actual = hashlib.sha1(code).hexdigest()
        ok = len(code) == end - start and actual == expected
        if not ok:
            errors.append(f"Code-window hash/length mismatch: {label}")
        windows.append({
            "label": label, "range": f"0x{start:05X}..0x{end:05X}",
            "length_bytes": len(code), "sha1": actual, "matches": ok,
        })

    lookup_tables = []
    for label, start, end, expected in LOOKUP_TABLES:
        table = rom[start:end]
        actual = hashlib.sha1(table).hexdigest()
        ok = len(table) == end - start and actual == expected
        if not ok:
            errors.append(f"Lookup-table hash/length mismatch: {label}")
        lookup_tables.append({
            "label": label, "range": f"0x{start:05X}..0x{end:05X}",
            "length_bytes": len(table), "sha1": actual, "matches": ok,
        })

    calls = []
    for pc, expected_bytes, expected_target, label in CALLS:
        actual = rom[pc:pc + 4]
        displacement = int.from_bytes(actual[2:4], "big", signed=True) if len(actual) == 4 else 0
        target = pc + 4 + displacement
        ok = actual == expected_bytes and target == expected_target
        if not ok:
            errors.append(f"Factory Element setup call mismatch at 0x{pc:05X}")
        calls.append({
            "pc": f"0x{pc:05X}", "target": f"0x{target:05X}",
            "expected_target": f"0x{expected_target:05X}",
            "operation": label, "bytes": actual.hex(" "), "matches": ok,
        })

    runtime_call_edges = []
    for pc, encoded, expected_target, kind, label in DIRECT_CALLS:
        expected = bytes.fromhex(encoded)
        actual = rom[pc:pc + len(expected)]
        if kind == "absolute-24" and len(actual) == 4:
            target = int.from_bytes(actual[1:4], "big")
        elif kind == "relative-16" and len(actual) == 4:
            displacement = int.from_bytes(actual[2:4], "big", signed=True)
            target = pc + 4 + displacement
        elif kind == "relative-8" and len(actual) == 2:
            displacement = int.from_bytes(actual[1:2], "big", signed=True)
            target = pc + 2 + displacement
        else:
            target = -1
        ok = actual == expected and target == expected_target
        if not ok:
            errors.append(f"Runtime call edge mismatch at 0x{pc:05X}: {label}")
        runtime_call_edges.append({
            "pc": f"0x{pc:05X}", "target": f"0x{target:05X}",
            "expected_target": f"0x{expected_target:05X}",
            "kind": kind, "operation": label,
            "bytes": actual.hex(" "), "matches": ok,
        })

    anchors = []
    for pc, encoded, description in ANCHORS:
        expected = bytes.fromhex(encoded)
        actual = rom[pc:pc + len(expected)]
        ok = actual == expected
        if not ok:
            errors.append(f"Instruction anchor mismatch at 0x{pc:05X}: {description}")
        anchors.append({
            "pc": f"0x{pc:05X}", "bytes": actual.hex(" "),
            "description": description, "matches": ok,
        })

    return {
        "ok": not errors,
        "rom": {
            "file": ROM_NAME, "size_bytes": len(raw), "crc32": raw_crc,
            "sha1": raw_sha1, "matches_mame": raw_ok,
            "normalized_sha256": normalized_sha256,
            "normalized_matches": normalized_ok,
        },
        "factory_element_builder_calls": calls,
        "runtime_call_graph_edges": runtime_call_edges,
        "code_windows": windows,
        "lookup_tables": lookup_tables,
        "instruction_anchors": anchors,
        "verified_scope": [
            "The factory Element setup block calls the PEG key-scaling routine and two PEG velocity-sensitivity routines.",
            "The listed PEG/FEG routines read the corresponding factory Element bytes and normalized H8 velocity/key RAM.",
            "The AEG builder reads Element +0x47..+0x4A; the +0x4A release byte is transformed using context +0x1C, runtime context index +0x3F, conversion table 0x3A302, and signed key-scaling result +0x4B. The key-scaling routine derives +0x4B from normalized key - Element +0x45 and (Element +0x44 - 0x40) << 4 using a 16-bit unsigned multiply, then stores the product low-word high byte.",
            "Element +0x46 is converted through table 0x3A03C into a 16-bit word at runtime +0x86. The updater tests the word; when nonzero it clears it, decrements global count 0x611D7F and skips the channel-register write on that pass. The zero-word path reads the independent release payload from +0x8A.",
            "The refresh path writes (runtime +0x8A | 0x80) to per-channel SWP00 AWM2 offset 0x500 and 0xFF to offset 0x501. MAME's SWP00 register map identifies these as envelope decay speed and target; with bit 7 set and target 0xFF this is the hardware release operation.",
            "The four per-element context pointers at RAM 0x6115A2, 0x6115A6, 0x6115AA and 0x6115AE are checked independently; non-null pointers enter the 0x087AC slot initializer and are retained at runtime slot +0x06 for the AEG context reads.",
            "The AEG selector uses context +0x03 only when runtime slot +0x4A is zero, global RAM 0x6115E6 is nonzero, and context +0x01 is below 0x40; otherwise it uses selector fallback class 0x0E and release index 1.",
            "The selector lookup tables at 0x3A66A, 0x3A6EA and 0x3A76A, and the release-rate conversion table at 0x3A302, are fingerprinted independently.",
            "The active-slot dispatcher multiplies a slot ID by 0x9A to address the matching runtime voice, then passes the same ID to the updater; the updater doubles it to address the corresponding SWP00 AWM2 channel at 0x200000 + 2*ID.",
            "The 0x05FC0 normalizer chooses either PartState +0x0C/+0x0D or, when PartState +0xE3 is 1, the expanded object at 0x60FDAE +0x0D/+0x0E.",
        ],
        "evidence_boundary": (
            "This audit verifies ROM bytes, call targets, runtime object offsets and the AWM2 "
            "release write sequence. It does not yet reproduce the complete dynamic context "
            "builder in the C++ renderer, the sample-accurate timing of the delayed update, "
            "or every factory AEG attack/decay stage."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path,
                        help="qs300.zip or a directory containing xq056e0.ic09")
    args = parser.parse_args()
    try:
        result = audit(args.rom_source)
    except Exception as exc:
        result = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(result, indent=2))
    return 0 if result.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
