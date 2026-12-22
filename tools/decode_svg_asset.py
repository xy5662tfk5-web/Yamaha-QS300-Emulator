#!/usr/bin/env python3
"""Copy and validate the complete QS300 3D SVG panel resource.

The canonical source is stored as a normal UTF-8 SVG file in
assets/qs300_panel_svg/qs300_front_panel_3d.svg. Older split gzip/Base64
segments are retained only for history and are no longer part of the build.
"""
from __future__ import annotations

import pathlib
import sys

if len(sys.argv) != 3:
    raise SystemExit("usage: decode_svg_asset.py ASSET_DIRECTORY OUTPUT.svg")

source_dir = pathlib.Path(sys.argv[1])
target = pathlib.Path(sys.argv[2])
source = source_dir / "qs300_front_panel_3d.svg"

if not source.is_file():
    raise SystemExit(f"missing canonical panel SVG: {source}")

svg = source.read_bytes()
if b"<svg" not in svg[:2048] or b"</svg>" not in svg[-4096:]:
    raise SystemExit(f"canonical panel is not a complete SVG document: {source}")

target.parent.mkdir(parents=True, exist_ok=True)
target.write_bytes(svg)
print(f"copied validated QS300 vector panel: {len(svg)} bytes")
