#!/usr/bin/env python3
"""Verify QS300 MainCPU MIDI packet trailers and the SubCPU slot-routing consumer."""
from __future__ import annotations
import argparse, hashlib, json, zipfile, zlib
from pathlib import Path

ROM = {
    "xq055e0.ic04": (0x100000, "abdbcc1f", "998c3cd5b14d407cb0e1fcdea9a9f585cf73fe5a"),
    "xq320e0.ic24": (0x100000, "5fe1a151", "7e06716795fdd24e33a922a1f3fe77e6082b2abb"),
    "xq056e0.ic09": (0x080000, "ff0ed0f9", "be80b5e7c701db708e435c2c825d562cf20a284e"),
}
MAIN_FP = (0x200000, "938e8f14", "094f1a606ac2394a81e07b6cbbc187a997ee1081")
MAIN_PACKETS = {
    "cc4": (0x3BB8, "fd b8 6a ad 00 60 42 c0 fd 04 6a ad 00 60 42 c1 fd 01 6a ad 00 60 42 c2 fd 02 6a ad 00 60 42 c3 79 01 00 04 7a 00 00 60 42 c0 5e 00 f6 1c", "B8 04 01 02", 4),
    "cc_dynamic_controller": (0x3BE6, "fd b8 6a ad 00 60 42 c0 18 dd 6a ad 00 60 42 c1 fd 7f 6a ad 00 60 42 c2 fd 02 6a ad 00 60 42 c3 79 01 00 04 7a 00 00 60 42 c0 5e 00 f6 1c", "B8 <dynamic-controller> 7F 02", 4),
    "cc32_dynamic_value": (0x3C14, "fd b8 6a ad 00 60 42 c0 fd 20 6a ad 00 60 42 c1 18 dd 6a ad 00 60 42 c2 fd 02 6a ad 00 60 42 c3 79 01 00 04 7a 00 00 60 42 c0 5e 00 f6 1c", "B8 20 <dynamic-value> 02", 4),
    "program_change": (0x3C42, "fd c8 6a ad 00 60 42 c0 18 dd 6a ad 00 60 42 c1 fd 02 6a ad 00 60 42 c2 79 01 00 03 7a 00 00 60 42 c0 5e 00 f6 1c", "C8 <dynamic-program> 02", 3),
}
SUB_CHECKS = {
    "status_read": (0x241A, "17 74 78 40 6a 28 00 61 11 32"),
    "data1_read": (0x2448, "78 40 6a 20 00 61 11 32"),
    "midi_length_lookup": (0x2450, "0c 8c 17 54 11 94 11 94 11 94 11 94 79 64 00 07 17 f4 78 40 6a 2c 00 02 f8 44 ac 03 46 1c"),
    "optional_data2_read": (0x2482, "78 40 6a 29 00 61 11 32"),
    "routing_tag_read": (0x249E, "78 40 6a 2c 00 61 11 32"),
    "routing_tag_store": (0x24A6, "6a ac 00 61 1f 03"),
    "channel_nibble_extract": (0x24AC, "0c 86 e6 0f"),
}
ROUTING_CODE = bytes.fromhex(
    "6a ac 00 61 1f 03 0c 86 e6 0f ac 02 46 06 86 10 58 00 00 10 "
    "ac 04 46 06 86 10 58 00 00 06 ac 03 46 02 f6 1f 0c 6c 17 54 "
    "17 74 78 40 6a 2c 00 03 8c 88 6a ac 00 61 15 61 17 54 79 0c "
    "01 20 52 c4 7a 14 00 60 c5 ae 01 00 6b a4 00 61 15 58 6e c6 01 0d")

def read_rom(src: Path, name: str) -> bytes:
    if src.is_dir():
        p = src / name
        if not p.is_file(): raise FileNotFoundError(p)
        return p.read_bytes()
    with zipfile.ZipFile(src) as z:
        hits = [n for n in z.namelist() if Path(n).name.lower() == name.lower()]
        if len(hits) != 1: raise FileNotFoundError(f"Expected one {name}; found {len(hits)}")
        return z.read(hits[0])

def fp(b: bytes) -> tuple[int, str, str]:
    return len(b), f"{zlib.crc32(b) & 0xffffffff:08x}", hashlib.sha1(b).hexdigest()

def normalize(b: bytes) -> bytes:
    if len(b) & 1: raise ValueError("Odd H8 ROM size")
    out = bytearray(b); out[::2], out[1::2] = b[1::2], b[::2]
    return bytes(out)

def audit(src: Path) -> dict:
    raw = {n: read_rom(src, n) for n in ROM}
    for n, b in raw.items():
        if fp(b) != ROM[n]: raise ValueError(f"ROM fingerprint mismatch: {n}: {fp(b)}")
    main = normalize(raw["xq055e0.ic04"]) + normalize(raw["xq320e0.ic24"])
    if fp(main) != MAIN_FP: raise ValueError("Assembled MainCPU fingerprint mismatch")
    sub = normalize(raw["xq056e0.ic09"])
    packets = {}
    for name, (pc, hexcode, frame, count) in MAIN_PACKETS.items():
        expected = bytes.fromhex(hexcode); actual = main[pc:pc+len(expected)]
        if actual != expected: raise ValueError(f"MainCPU packet signature mismatch at {pc:#x}")
        packets[name] = {"pc": f"0x{pc:06X}", "sha1": hashlib.sha1(actual).hexdigest(),
                         "packet_template": frame, "send_count": count, "sender": "0x00F61C",
                         "buffer": "0x006042C0", "call_reachability": "not established"}
    parser = {}
    for name, (pc, hexcode) in SUB_CHECKS.items():
        expected = bytes.fromhex(hexcode)
        if sub[pc:pc+len(expected)] != expected: raise ValueError(f"SubCPU parser signature mismatch: {name}")
        parser[name] = f"0x{pc:05X}"
    if sub[0x24A6:0x24A6+len(ROUTING_CODE)] != ROUTING_CODE:
        raise ValueError("SubCPU routing transform signature mismatch")
    lengths = sub[0x2F844:0x2F84C]
    if lengths != bytes.fromhex("03 03 03 03 02 02 03 00"):
        raise ValueError("MIDI event-length table mismatch")
    table = sub[0x38C88:0x38CA8]
    if sorted(table) != list(range(32)): raise ValueError("Part-state forward table is not a permutation")
    routes = []
    for status, tag, midi_len in ((0xB8, 0x02, 3), (0xC8, 0x02, 2)):
        n = (status >> 4) & 7
        if lengths[n] != midi_len: raise ValueError("Status class does not match MIDI byte count")
        channel = status & 15
        norm_index = channel + 16 if tag in (2, 4) else (31 if tag == 3 else channel)
        slot = table[norm_index]
        routes.append({"status": f"0x{status:02X}", "tag": f"0x{tag:02X}",
                       "midi_bytes_including_status": midi_len, "packet_bytes": midi_len+1,
                       "normalized_index": norm_index, "slot": slot,
                       "state_record": f"0x{0x60C5AE + slot*0x120:06X}"})
    return {
        "schema": "QS300_H8_MIDI_PACKET_ROUTING_AUDIT_V1",
        "rom_fingerprints": {n: {"size": len(b), "crc32": fp(b)[1], "sha1": fp(b)[2]} for n,b in raw.items()},
        "assembled_maincpu": {"size": fp(main)[0], "crc32": fp(main)[1], "sha1": fp(main)[2]},
        "maincpu_packet_examples": packets, "subcpu_parser_sites": parser,
        "midi_length_table": {"offset": "0x2F844", "bytes": lengths.hex(" "),
                               "meaning": "MIDI event length including status byte"},
        "routing_tag": {"read_pc": "0x249E", "store_pc": "0x24A6", "ram": "0x611F03",
                        "tag_02_or_04": "channel nibble + 0x10", "tag_03": "index 0x1F",
                        "other": "channel nibble", "routine_sha1": hashlib.sha1(ROUTING_CODE).hexdigest()},
        "route_examples": routes,
        "limits": ["MainCPU code windows verified; enclosing caller reachability not asserted.",
                   "Tag 0x02 is shown by the selected MainCPU examples; 0x03/0x04 only by the SubCPU transform.",
                   "Yamaha-level meaning of tags and factory Voice/Element selection remain unresolved."]
    }

def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("rom_source", type=Path, help="qs300.zip or extracted original ROM directory")
    ap.add_argument("--output", type=Path, default=Path("reports/qs300_h8_midi_packet_routing_audit.json"))
    a = ap.parse_args(); report = audit(a.rom_source)
    a.output.parent.mkdir(parents=True, exist_ok=True)
    a.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"ok": True, "packet_windows": len(report["maincpu_packet_examples"]),
                      "parser_sites": len(report["subcpu_parser_sites"]), "routes": report["route_examples"]}, indent=2))
    print(f"Wrote {a.output}"); return 0

if __name__ == "__main__": raise SystemExit(main())
