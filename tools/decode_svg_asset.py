#!/usr/bin/env python3
"""Reassemble the split gzip+base64 SVG resource used by the JUCE plugin."""
from __future__ import annotations
import base64
import gzip
import pathlib
import sys

if len(sys.argv) != 3:
    raise SystemExit("usage: decode_svg_asset.py ASSET_DIRECTORY OUTPUT.svg")

source_dir = pathlib.Path(sys.argv[1])
target = pathlib.Path(sys.argv[2])
parts = sorted(source_dir.glob("qs300_panel_part_*.b64"))
if not parts:
    raise SystemExit(f"no qs300_panel_part_*.b64 files found in {source_dir}")

chunks = []
for part in parts:
    chunk = part.read_bytes().strip()
    # Resource pieces are fixed at 8,000 Base64 characters except the final
    # piece. Trim a single trailing copy artifact if a segment is 8,001 long.
    if len(chunk) == 8001:
        chunk = chunk[:8000]
    chunks.append(chunk)

encoded = b"".join(chunks)
payload = base64.b64decode(encoded, validate=True)
svg = gzip.decompress(payload)
if b"<svg" not in svg[:2048] or b"</svg>" not in svg[-4096:]:
    raise SystemExit("decoded panel asset is not a complete SVG document")
target.parent.mkdir(parents=True, exist_ok=True)
target.write_bytes(svg)
print(f"decoded QS300 vector panel: {len(svg)} bytes from {len(parts)} parts")
