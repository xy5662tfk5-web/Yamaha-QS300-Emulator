#!/usr/bin/env python3
"""Verify the QS300 SubCPU diagnostic SWP00 sample-test routine.

Read-only audit: checks the raw ROM fingerprints, H8 word-swap, exact
firmware code and table-to-register transfers, then decodes the addressed
Wave ROM data as the MAME SWP00 packed-PCM12 stream.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import zipfile
import zlib
from pathlib import Path

SUBCPU = "xq056e0.ic09"
WAVE_A = "xq057c0.ic10"
WAVE_B = "xq058c0.ic11"
EXPECTED = {
    SUBCPU: (0x80000, "ff0ed0f9", "be80b5e7c701db708e435c2c825d562cf20a284e"),
    WAVE_A: (0x200000, "d4adbc7e", "32f653c7644d060f5a6d63a435ae3a7412386d92"),
    WAVE_B: (0x200000, "7b68f475", "adf68689b4842ec5bc9b0ea1bb99cf66d2dec4de"),
}
WAVE_REGION = (0x400000, "4261c0bc", "5286b933976f9e3a9ca82523b8d591b616cf9479")
WRAPPER_RANGE = (0x1551A, 0x15556)
WRAPPER_SHA1 = "0b088c4e709b474b765c1f87a306893abc873c33"
SETUP_RANGE = (0x15556, 0x1563A)
SETUP_SHA1 = "e7c63bee23fee44bb01ec6aa07a2cfa23b7ae589"
# (field name, table byte address, SWP00 register, H8 PC)
TRANSFERS = [
    ("start_high", 0x3F74C, 0x140, 0x155CE),
    ("start_low",  0x3F74D, 0x141, 0x155D8),
    ("loop_high",  0x3F74F, 0x6C0, 0x155E2),
    ("loop_low",   0x3F750, 0x6C1, 0x155EC),
    ("format",     0x3F754, 0x600, 0x155F6),
    ("address_high", 0x3F751, 0x601, 0x15600),
    ("address_mid",  0x3F752, 0x640, 0x1560A),
    ("address_low",  0x3F753, 0x641, 0x15614),
]


def read_member(source: Path, member: str) -> bytes:
    if source.is_dir():
        path = source / member
        if not path.is_file():
            raise FileNotFoundError(f"Missing ROM: {path}")
        return path.read_bytes()
    if not zipfile.is_zipfile(source):
        raise ValueError("Input must be a ZIP archive or extracted ROM directory")
    with zipfile.ZipFile(source) as archive:
        matches = [n for n in archive.namelist() if Path(n).name.lower() == member.lower()]
        if len(matches) != 1:
            raise FileNotFoundError(f"Expected exactly one {member}, found {len(matches)}")
        return archive.read(matches[0])


def fp(data: bytes) -> dict:
    return {"size_bytes": len(data), "crc32": f"{zlib.crc32(data) & 0xffffffff:08x}",
            "sha1": hashlib.sha1(data).hexdigest()}


def check_fp(data: bytes, expected: tuple) -> bool:
    value = fp(data)
    return (value["size_bytes"], value["crc32"], value["sha1"]) == expected


def normalize_h8(data: bytes) -> bytes:
    if len(data) & 1:
        raise ValueError("H8 ROM has odd byte length")
    out = bytearray(data)
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)


def read_word_le(data: bytes, at: int) -> int:
    if at < 0 or at + 2 > len(data):
        raise ValueError(f"Wave ROM read out of range at 0x{at:X}")
    return data[at] | (data[at + 1] << 8)


def signed16(value: int) -> int:
    value &= 0xffff
    return value - 0x10000 if value & 0x8000 else value


def pcm12_sample(wave: bytes, address: int, index: int) -> int:
    base = address + (index // 4) * 6
    sub = index & 3
    if sub == 0:
        return signed16(read_word_le(wave, base) << 4)
    if sub == 1:
        x, y = read_word_le(wave, base), read_word_le(wave, base + 2)
        return signed16(((x >> 8) | (y << 8)) & 0xfff0)
    if sub == 2:
        y, z = read_word_le(wave, base + 2), read_word_le(wave, base + 4)
        return signed16(((y >> 4) & 0x0ff0) | (z << 12))
    return signed16(read_word_le(wave, base + 4) & 0xfff0)


def dominant_bin(samples: list[int]) -> int:
    count = len(samples)
    best_k, best_mag = 0, -1.0
    for k in range(1, count // 2 + 1):
        re = im = 0.0
        for n, value in enumerate(samples):
            angle = 2.0 * math.pi * k * n / count
            re += value * math.cos(angle)
            im -= value * math.sin(angle)
        mag = math.hypot(re, im)
        if mag > best_mag:
            best_k, best_mag = k, mag
    return best_k


def audit(source: Path, sample_rate: int = 44100) -> dict:
    errors = []
    raw = {name: read_member(source, name) for name in EXPECTED}
    rom_fps = {name: {**fp(data), "matches_mame": check_fp(data, EXPECTED[name])}
               for name, data in raw.items()}
    for name, data in raw.items():
        if not check_fp(data, EXPECTED[name]):
            errors.append(f"{name} fingerprint mismatch")

    sub = normalize_h8(raw[SUBCPU])
    wave = raw[WAVE_A] + raw[WAVE_B]
    wave_fp = fp(wave)
    wave_ok = (wave_fp["size_bytes"], wave_fp["crc32"], wave_fp["sha1"]) == WAVE_REGION
    if not wave_ok:
        errors.append("Assembled Wave ROM fingerprint mismatch")

    wrapper_hash = hashlib.sha1(sub[WRAPPER_RANGE[0]:WRAPPER_RANGE[1]]).hexdigest()
    setup_hash = hashlib.sha1(sub[SETUP_RANGE[0]:SETUP_RANGE[1]]).hexdigest()
    if wrapper_hash != WRAPPER_SHA1:
        errors.append("Left/right pan wrapper code fingerprint mismatch")
    if setup_hash != SETUP_SHA1:
        errors.append("Common sample setup code fingerprint mismatch")

    transfers = []
    for name, table_at, reg, pc in TRANSFERS:
        expected_load = b"\x6a\x2d" + table_at.to_bytes(4, "big")
        expected_store = b"\x6e\xed" + reg.to_bytes(2, "big")
        load, store = sub[pc:pc + 6], sub[pc + 6:pc + 10]
        ok = load == expected_load and store == expected_store
        if not ok:
            errors.append(f"Table transfer for {name} mismatches at 0x{pc:05X}")
        transfers.append({"field": name, "table_address": f"0x{table_at:05X}",
                          "swp00_register": f"0x{reg:03X}", "pc": f"0x{pc:05X}",
                          "instruction_bytes_match": ok})

    b = lambda at: sub[at]
    start = (b(0x3F74C) << 8) | b(0x3F74D)
    loop = (b(0x3F74F) << 8) | b(0x3F750)
    address = (b(0x3F751) << 16) | (b(0x3F752) << 8) | b(0x3F753)
    fmt = b(0x3F754)
    actual = {"start": start, "loop": loop, "address": address, "format": fmt}
    expected = {"start": 0, "loop": 441, "address": 0x07ED0A, "format": 0x40}
    for name, value in expected.items():
        if actual[name] != value:
            errors.append(f"Unexpected stream {name}: {actual[name]} != {value}")

    fmt_mode = fmt >> 6
    if fmt_mode != 1:
        errors.append("Diagnostic stream is not packed PCM12 (format >> 6 must equal 1)")
    packed_bytes = ((loop + 3) // 4) * 6
    can_decode = (wave_ok and actual == expected and fmt_mode == 1
                  and address + packed_bytes <= len(wave))
    samples = [pcm12_sample(wave, address, i) for i in range(loop)] if can_decode else []
    peak = max((abs(x) for x in samples), default=0)
    mean = sum(samples) / len(samples) if samples else 0.0
    rms = math.sqrt(sum(x*x for x in samples) / len(samples)) if samples else 0.0
    bin10 = dominant_bin(samples) if samples else 0
    hz = bin10 * sample_rate / len(samples) if samples else 0.0
    if samples and (len(samples) != 441 or peak < 32000 or rms < 20000 or bin10 != 10):
        errors.append("Decoded diagnostic loop does not match the 441-sample, ~1-kHz tone")

    return {
        "ok": not errors,
        "rom_fingerprints": rom_fps,
        "assembled_wave_rom": {**wave_fp, "matches_mame": wave_ok},
        "firmware_code": {
            "normalization": "MAME ROM_LOAD16_WORD_SWAP",
            "wrapper_range": "0x1551A..0x15556", "wrapper_sha1": wrapper_hash,
            "wrapper_matches": wrapper_hash == WRAPPER_SHA1,
            "sample_setup_range": "0x15556..0x1563A", "sample_setup_sha1": setup_hash,
            "sample_setup_matches": setup_hash == SETUP_SHA1,
            "table_to_register_transfers": transfers,
        },
        "diagnostic_stream": {
            "table_address": "0x03F74C",
            "table_bytes": {f"0x{x:05X}": f"0x{sub[x]:02X}" for x in range(0x3F74C, 0x3F755)},
            "start_samples_before_loop": start,
            "loop_samples": loop,
            "sample_address": f"0x{address:06X}",
            "format_control": f"0x{fmt:02X}",
            "format": "packed PCM12" if fmt_mode == 1 else f"mode {fmt_mode}",
            "initial_phase": "0x8000 (in verified setup-code window)",
            "pitch_word": "0x0800 (in verified setup-code window)",
            "decoded_wave": {
                "sample_rate_hz": sample_rate, "samples": len(samples),
                "packed_bytes": packed_bytes, "peak_abs": peak,
                "rms": round(rms, 3), "mean": round(mean, 3),
                "dominant_dft_bin": bin10, "dominant_frequency_hz": round(hz, 3),
            },
        },
        "interpretation": (
            "Firmware programs a channel-0 diagnostic loop at Wave ROM 0x07ED0A: "
            "441 packed-PCM12 samples, no pre-loop segment, pitch 0x0800. "
            "Decoded at 44.1 kHz, its strongest DFT component is 1 kHz. "
            "The previously reported 0x0A4000/PCM16 interpretation is not supported "
            "by the verified code and table bytes. This is a diagnostic tone, not a "
            "factory voice descriptor; do not use it to rewrite the community voice catalog."
        ),
        "errors": errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom_source", type=Path, help="qs300.zip or extracted ROM directory")
    parser.add_argument("--sample-rate", type=int, default=44100)
    args = parser.parse_args()
    if args.sample_rate <= 0:
        parser.error("--sample-rate must be positive")
    try:
        result = audit(args.rom_source, args.sample_rate)
    except Exception as exc:
        result = {"ok": False, "errors": [str(exc)]}
    print(json.dumps(result, indent=2))
    return 0 if result.get("ok") else 2


if __name__ == "__main__":
    raise SystemExit(main())
