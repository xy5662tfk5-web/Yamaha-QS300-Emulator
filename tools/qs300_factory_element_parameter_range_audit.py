#!/usr/bin/env python3
"""Check all QS300 factory Voice Element parameters against Yamaha Table 2-4."""
from __future__ import annotations

import argparse
import json
from pathlib import Path

# The ROM parser lives beside this tool in the tools/ directory.
from qs300_factory_voice_rom_audit import parse

SCALAR_RANGES = {
    "filter_curve": (0, 1),
    "lfo_wave": (0, 2),
    "lfo_phase_init": (0, 1),
    "lfo_speed": (0, 63),
    "plfo_delay": (0, 127),
    "plfo_fade_time": (0, 127),
    "lfo_pmd": (0, 63),
    "lfo_fmd": (0, 15),
    "lfo_amd": (0, 31),
    "note_shift": (-32, 32),
    "detune_cents": (-50, 50),
    "pitch_scaling_rate": (0, 5),
    "pitch_scaling_center": (0, 127),
    "pitch_eg_depth": (0, 3),
    "peg_depth_velocity_level_sensitivity": (-7, 7),
    "peg_depth_velocity_rate_sensitivity": (-7, 7),
    "peg_depth_rate_scaling": (-7, 7),
    "peg_rate_scaling_center": (0, 127),
    "filter_resonance": (0, 63),
    "filter_velocity_sensitivity": (0, 7),
    "filter_cutoff": (0, 127),
    "feg_velocity_level_sensitivity": (-7, 7),
    "feg_velocity_rate_sensitivity": (-7, 7),
    "feg_rate_scaling": (-7, 7),
    "feg_rate_scaling_center": (0, 127),
    "element_level": (0, 127),
    "velocity_curve": (0, 6),
    "pan": (0, 15),
    "aeg_rate_scaling": (-7, 7),
    "aeg_rate_scaling_center": (0, 127),
    "aeg_key_on_delay": (0, 15),
    "aeg_attack": (0, 63),
    "aeg_decay1": (0, 63),
    "aeg_decay2": (0, 63),
    "aeg_release": (0, 63),
    "aeg_decay1_level": (0, 127),
    "aeg_decay2_level": (0, 127),
    "address_offset": (0, 0x3FFF),
    "resonance_sensitivity": (-7, 7),
}
ARRAY_RANGES = {
    "peg_rates": (0, 63),
    "peg_levels": (0, 127),
    "feg_rates": (0, 63),
    "feg_levels": (0, 127),
    "filter_scaling_offsets": (-63, 64),
    "level_scaling_offsets": (-63, 64),
}
BREAKPOINT_FIELDS = ("filter_scaling_breakpoints", "level_scaling_breakpoints")


def audit(records: list[dict]) -> dict:
    violations: list[dict] = []
    scalar_checks = 0
    array_checks = 0
    active_elements = 0

    for voice in records:
        for element in voice["elements"]:
            active_elements += 1
            context = {"voice_slot": voice["slot"], "element": element["element"]}

            for field, (low, high) in SCALAR_RANGES.items():
                scalar_checks += 1
                value = element[field]
                if not low <= value <= high:
                    violations.append({**context, "field": field, "value": value,
                                       "expected": [low, high]})

            for field, (low, high) in ARRAY_RANGES.items():
                for index, value in enumerate(element[field]):
                    array_checks += 1
                    if not low <= value <= high:
                        violations.append({**context, "field": field, "index": index,
                                           "value": value, "expected": [low, high]})

            # Yamaha defines breakpoint ranges as 00..7C, 01..7D, 02..7E, 03..7F.
            for field in BREAKPOINT_FIELDS:
                for index, value in enumerate(element[field]):
                    array_checks += 1
                    low, high = index, 0x7C + index
                    if not low <= value <= high:
                        violations.append({**context, "field": field, "index": index,
                                           "value": value, "expected": [low, high]})

            if not 0 <= element["note_low"] <= element["note_high"] <= 127:
                violations.append({**context, "field": "note_limits",
                                   "value": [element["note_low"], element["note_high"]]})
            if not 1 <= element["velocity_low"] <= element["velocity_high"] <= 127:
                violations.append({**context, "field": "velocity_limits",
                                   "value": [element["velocity_low"], element["velocity_high"]]})

    return {
        "active_elements": active_elements,
        "scalar_values_checked": scalar_checks,
        "array_values_checked": array_checks,
        "all_values_within_yamaha_ranges": not violations,
        "violation_count": len(violations),
        "violations": violations,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("qs300_zip", type=Path)
    parser.add_argument("--output", type=Path,
                        default=Path("reports/qs300_factory_element_parameter_ranges.json"))
    args = parser.parse_args()

    rom_report = parse(str(args.qs300_zip))
    result = audit(rom_report["records"])
    result["schema"] = "QS300_FACTORY_ELEMENT_PARAMETER_RANGE_AUDIT_V1"
    result["source_rom"] = rom_report["roms"]["xq056e0.ic09"]

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in result.items()
                      if key not in ("violations", "source_rom")}, indent=2))
    print(f"Wrote {args.output}")
    return 0 if result["all_values_within_yamaha_ranges"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
