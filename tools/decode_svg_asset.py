#!/usr/bin/env python3
"""Decode the embedded gzip+base64 QS300 SVG panel resource during CMake configure."""
from __future__ import annotations

import base64
import gzip
import pathlib
import sys

if len(sys.argv) != 3:
    raise SystemExit("usage: decode_svg_asset.py INPUT.b64 OUTPUT.svg")

source = pathlib.Path(sys.argv[1])
target = pathlib.Path(sys.argv[2])
payload = base64.b64decode(source.read_bytes(), validate=True)
svg = gzip.decompress(payload)
if b"<svg" not in svg[:2048] or b"</svg>" not in svg[-4096:]:
    raise SystemExit("decoded panel asset is not a complete SVG document")
target.parent.mkdir(parents=True, exist_ok=True)
target.write_bytes(svg)
print(f"decoded QS300 vector panel: {len(svg)} bytes")
