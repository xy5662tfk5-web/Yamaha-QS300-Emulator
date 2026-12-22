#!/usr/bin/env python3
"""Inventory native Yamaha QS300 disk-data files stored inside repository ZIPs.

The report is forensic metadata only: file names, sizes, hashes, byte signatures,
printable strings and MIDI/SysEx markers. It does not rewrite or infer an
undocumented Q3A/Q3V/Q3S/QVB parser.
"""
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import math
import re
import zipfile
from pathlib import Path
from typing import Any

NATIVE_EXTENSIONS = {".q3a", ".q3v", ".q3s", ".q3h", ".q3p", ".qvb"}
AUDIO_MIDI_EXTENSIONS = {".mid", ".midi", ".syx", ".sysx", ".esq"}


def shannon_entropy(data: bytes) -> float:
    if not data:
        return 0.0
    counts = collections.Counter(data)
    total = len(data)
    return round(-sum((n / total) * math.log2(n / total) for n in counts.values()), 4)


def printable_strings(data: bytes, minimum: int = 4, limit: int = 80) -> list[str]:
    found = re.findall(rb"[\x20-\x7e]{%d,}" % minimum, data)
    return [item.decode("ascii", "replace")[:160] for item in found[:limit]]


def classify(data: bytes) -> list[str]:
    tags: list[str] = []
    if data.startswith(b"MThd"):
        tags.append("standard-midi")
    if data.startswith(b"PK\x03\x04"):
        tags.append("zip-container")
    if data.startswith(b"\x1f\x8b"):
        tags.append("gzip")
    if data.startswith(b"\xF0") or b"\xF0\x43" in data[:512]:
        tags.append("sysex-marker-present")
    if b"MThd" in data[:4096]:
        tags.append("embedded-midi-header")
    if len(data) >= 4 and not any(data[:4]):
        tags.append("zero-prefix")
    if all(byte < 0x80 for byte in data[:min(256, len(data))]):
        tags.append("first-256-bytes-seven-bit-clean")
    return tags or ["unknown-binary"]


def inspect_entry(archive_name: str, entry_name: str, data: bytes) -> dict[str, Any]:
    return {
        "archive": archive_name,
        "entry": entry_name,
        "extension": Path(entry_name).suffix.lower(),
        "size_bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "entropy_bits_per_byte": shannon_entropy(data),
        "signature_tags": classify(data),
        "first_128_bytes_hex": data[:128].hex(),
        "last_32_bytes_hex": data[-32:].hex() if len(data) >= 32 else data.hex(),
        "printable_strings": printable_strings(data),
        "f0_byte_count": data.count(b"\xF0"),
        "f7_byte_count": data.count(b"\xF7"),
        "mthd_marker_count": data.count(b"MThd"),
    }


def scan_archive(path: Path) -> dict[str, Any]:
    result: dict[str, Any] = {
        "archive": path.name,
        "entry_count": 0,
        "extension_counts": {},
        "native_files": [],
        "text_documents": [],
    }
    try:
        with zipfile.ZipFile(path) as archive:
            names = [n for n in archive.namelist() if not n.endswith("/")]
            result["entry_count"] = len(names)
            result["extension_counts"] = dict(sorted(collections.Counter(
                Path(n).suffix.lower() or "[no extension]" for n in names
            ).items()))
            for name in names:
                extension = Path(name).suffix.lower()
                data = archive.read(name)
                if extension in NATIVE_EXTENSIONS:
                    result["native_files"].append(
                        inspect_entry(path.name, name, data)
                    )
                elif extension in {".txt", ".doc", ".readme"} and len(data) <= 65536:
                    decoded = None
                    encoding_used = None
                    for encoding in ("utf-8-sig", "cp1252", "latin-1"):
                        try:
                            candidate = data.decode(encoding)
                        except UnicodeDecodeError:
                            continue
                        if sum(ch.isprintable() or ch in "\\r\\n\\t" for ch in candidate) / max(1, len(candidate)) > 0.95:
                            decoded = candidate
                            encoding_used = encoding
                            break
                    if decoded is not None:
                        result["text_documents"].append({
                            "archive": path.name,
                            "entry": name,
                            "size_bytes": len(data),
                            "sha256": hashlib.sha256(data).hexdigest(),
                            "encoding": encoding_used,
                            "text": decoded[:12000],
                        })
    except (OSError, zipfile.BadZipFile, RuntimeError) as exc:
        result["error"] = str(exc)
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("."))
    parser.add_argument("--output", type=Path,
                        default=Path("reports/qs300_native_disk_file_inventory.json"))
    args = parser.parse_args()
    archives = sorted(p for p in args.root.glob("*.zip") if p.is_file())
    results = [scan_archive(path) for path in archives]
    native = [f for archive in results for f in archive["native_files"]]
    document = {
        "format": "QS300_NATIVE_DISK_FILE_INVENTORY_V1",
        "source_scope": "Native QS300 disk-data files and small accompanying text documents inside all top-level repository ZIP archives.",
        "archive_count": len(results),
        "native_file_count": len(native),
        "native_extension_counts": dict(sorted(collections.Counter(
            f["extension"] for f in native
        ).items())),
        "archives": results,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(document, indent=2, ensure_ascii=False) + "\n",
                           encoding="utf-8")
    for archive in results:
        print(f'{archive["archive"]}: {len(archive["native_files"])} native files, '
              f'extensions={archive["extension_counts"]}')
        for item in archive["native_files"]:
            print(f'  {item["entry"]}: {item["size_bytes"]} bytes, '
                  f'sha256={item["sha256"]}, tags={item["signature_tags"]}')
            print(f'    head={item["first_128_bytes_hex"][:96]}')
            if item["printable_strings"]:
                print(f'    strings={"; ".join(item["printable_strings"][:8])}')
    print(f'Wrote {args.output}')
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
