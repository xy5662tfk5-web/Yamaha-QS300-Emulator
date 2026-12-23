#!/usr/bin/env python3
"""Parse QS300 compact factory Normal Voice records from a MAME qs300.zip ROM set.

MAME loads xq056e0.ic09 and xq320e0.ic24 with ROM_LOAD16_WORD_SWAP.
This audit applies that pairwise byte swap before reading ROM offsets.
See docs/qs300-factory-voice-rom-layout.md.
"""
import argparse, collections, hashlib, json, zipfile, zlib

SUB_OFF = 0x64094
NAME_OFF = 0x2CF82
COMMON_SIZE = 0x3D
ELEMENT_SIZE = 0x50
VOICE_COUNT = 128

def swap_words(data):
    if len(data) & 1:
        raise ValueError("odd-sized ROM")
    out = bytearray(len(data))
    out[0::2], out[1::2] = data[1::2], data[0::2]
    return bytes(out)

def fingerprint(data):
    return {"size": len(data), "crc32": f"{zlib.crc32(data)&0xffffffff:08X}",
            "sha1": hashlib.sha1(data).hexdigest()}

def parse(archive_path):
    with zipfile.ZipFile(archive_path) as z:
        raw_sub = z.read("xq056e0.ic09")
        raw_main = z.read("xq320e0.ic24")
    sub, main = swap_words(raw_sub), swap_words(raw_main)
    names = []
    for i in range(VOICE_COUNT):
        b = main[NAME_OFF+i*12:NAME_OFF+(i+1)*12]
        names.append({"name": b[:10].decode("ascii","replace").rstrip(" \\x00"),
                      "category": b[11]})
    records, pos = [], SUB_OFF
    for i in range(VOICE_COUNT):
        common = sub[pos:pos+COMMON_SIZE]
        if len(common) != COMMON_SIZE:
            raise ValueError(f"truncated Common block at {pos:#x}")
        name = common[:10].decode("ascii","replace").rstrip(" \\x00")
        mask = common[0x0B]
        if mask & 0xF0:
            raise ValueError(f"unexpected element mask {mask:#x} at slot {i+1}")
        count = (mask & 15).bit_count()
        length = COMMON_SIZE + count*ELEMENT_SIZE + 1
        end = pos + length
        if end > len(sub) or sub[end-1] != 0:
            raise ValueError(f"bad record boundary/terminator at slot {i+1}")
        elements, ep = [], pos + COMMON_SIZE
        for e in range(4):
            if mask & (1 << e):
                b = sub[ep:ep+ELEMENT_SIZE]
                wave = ((b[0] & 0x7f) << 7) | (b[1] & 0x7f)
                elements.append({"element": e+1, "offset": f"{ep:#x}",
                    "wave_number": wave, "note_low": b[2], "note_high": b[3],
                    "velocity_low": b[4], "velocity_high": b[5],
                    "filter_curve": b[0x06], "lfo_wave": b[0x07],
                    "lfo_phase_init": b[0x08], "lfo_speed": b[0x09],
                    "plfo_delay": b[0x0a], "plfo_fade_time": b[0x0b],
                    "lfo_pmd": b[0x0c], "lfo_fmd": b[0x0d], "lfo_amd": b[0x0e],
                    "note_shift": b[0x0f]-0x40, "detune_cents": b[0x10]-0x40,
                    "pitch_scaling_rate": b[0x11], "pitch_scaling_center": b[0x12],
                    "pitch_eg_depth": b[0x13],
                    "peg_depth_velocity_level_sensitivity": b[0x14]-0x40,
                    "peg_depth_velocity_rate_sensitivity": b[0x15]-0x40,
                    "peg_depth_rate_scaling": b[0x16]-0x40,
                    "peg_rate_scaling_center": b[0x17],
                    "peg_rates": list(b[0x18:0x1c]), "peg_levels": list(b[0x1c:0x21]),
                    "filter_resonance": b[0x21], "filter_velocity_sensitivity": b[0x22],
                    "filter_cutoff": b[0x23],
                    "filter_scaling_breakpoints": list(b[0x24:0x28]),
                    "filter_scaling_offsets": [v-0x3f for v in b[0x28:0x2c]],
                    "feg_velocity_level_sensitivity": b[0x2c]-0x40,
                    "feg_velocity_rate_sensitivity": b[0x2d]-0x40,
                    "feg_rate_scaling": b[0x2e]-0x40,
                    "feg_rate_scaling_center": b[0x2f],
                    "feg_rates": list(b[0x30:0x34]), "feg_levels": list(b[0x34:0x39]),
                    "element_level": b[0x39],
                    "level_scaling_breakpoints": list(b[0x3a:0x3e]),
                    "level_scaling_offsets": [v-0x3f for v in b[0x3e:0x42]],
                    "velocity_curve": b[0x42], "pan": b[0x43],
                    "aeg_rate_scaling": b[0x44]-0x40,
                    "aeg_rate_scaling_center": b[0x45], "aeg_key_on_delay": b[0x46],
                    "aeg_attack": b[0x47], "aeg_decay1": b[0x48],
                    "aeg_decay2": b[0x49], "aeg_release": b[0x4a],
                    "aeg_decay1_level": b[0x4b], "aeg_decay2_level": b[0x4c],
                    "address_offset": ((b[0x4d]&0x7f)<<7)|(b[0x4e]&0x7f),
                    "resonance_sensitivity": b[0x4f]-0x40})
                ep += ELEMENT_SIZE
        records.append({"slot": i+1, "offset": f"{pos:#x}", "length": length,
            "name": name, "category": common[0x0a], "element_mask": mask,
            "element_count": count, "voice_level": common[0x0c],
            "velocity_sensitivity_depth": common[0x0d],
            "velocity_sensitivity_offset": common[0x0e],
            "reverb_send": common[0x0f], "chorus_send": common[0x10],
            "variation_type_msb": common[0x12], "variation_type_lsb": common[0x13],
            "play_mode": common[0x20], "elements": elements,
            "maincpu_name": names[i]["name"],
            "category_matches": common[0x0a] == names[i]["category"],
            "name_matches": name == names[i]["name"]})
        pos = end
    return {"schema":"QS300_FACTORY_VOICE_ROM_AUDIT_V1",
        "roms":{"xq056e0.ic09":fingerprint(raw_sub),
                "xq056e0.ic09_word_swapped":fingerprint(sub),
                "xq320e0.ic24":fingerprint(raw_main),
                "xq320e0.ic24_word_swapped":fingerprint(main)},
        "table_offsets":{"subcpu":hex(SUB_OFF),"maincpu_name_table":hex(NAME_OFF)},
        "validation":{"parsed_records":len(records),
            "zero_terminators":True,
            "category_matches":sum(r["category_matches"] for r in records),
            "name_matches":sum(r["name_matches"] for r in records),
            "element_count_distribution":dict(collections.Counter(str(r["element_count"]) for r in records)),
            "end_offset":hex(pos)},
        "records":records}

if __name__ == "__main__":
    p=argparse.ArgumentParser()
    p.add_argument("qs300_zip")
    p.add_argument("--out",default="qs300_factory_voice_audit.json")
    a=p.parse_args()
    result=parse(a.qs300_zip)
    with open(a.out,"w",encoding="utf-8") as f: json.dump(result,f,indent=2)
    print(json.dumps(result["validation"],indent=2))
    print("Wrote",a.out)
