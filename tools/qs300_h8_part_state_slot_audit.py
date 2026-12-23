#!/usr/bin/env python3
"""Verify the QS300 H8 part-state slot permutation and caller-side transform."""
from __future__ import annotations
import argparse, collections, hashlib, json, pathlib, zipfile, zlib
MEMBER="xq056e0.ic09"; ROM_SIZE=0x80000
CRC32="FF0ED0F9"; SHA1="be80b5e7c701db708e435c2c825d562cf20a284e"
TABLE_OFFSET=0x38C88; TABLE_ENTRIES=32; REVERSE_TABLE_OFFSET=0x38CA8
STATE_BASE=0x60C5AE; STATE_STRIDE=0x120; ROUTINE_OFFSET=0x24A0
ROUTINE_SHA1="3bb616ddd627596a3812ab58dfd12f151f93953f"
ROUTINE_BYTES=bytes.fromhex(
 "6a 2c 00 61 11 32 6a ac 00 61 1f 03 0c 86 e6 0f "
 "ac 02 46 06 86 10 58 00 00 10 ac 04 46 06 86 10 "
 "58 00 00 06 ac 03 46 02 f6 1f 0c 6c 17 54 17 74 "
 "78 40 6a 2c 00 03 8c 88 6a ac 00 61 15 61 17 54 "
 "79 0c 01 20 52 c4 7a 14 00 60 c5 ae 01 00 6b a4 "
 "00 61 15 58 6e c6 01 0d")
def load_rom(path:pathlib.Path)->bytes:
 with zipfile.ZipFile(path) as z: raw=z.read(MEMBER)
 if len(raw)!=ROM_SIZE: raise ValueError(f"{MEMBER}: expected {ROM_SIZE} bytes, got {len(raw)}")
 if f"{zlib.crc32(raw)&0xffffffff:08X}"!=CRC32: raise ValueError(f"{MEMBER}: raw CRC32 mismatch")
 if hashlib.sha1(raw).hexdigest()!=SHA1: raise ValueError(f"{MEMBER}: raw SHA-1 mismatch")
 n=bytearray(raw);n[0::2],n[1::2]=raw[1::2],raw[0::2];return bytes(n)
def main()->int:
 p=argparse.ArgumentParser(description=__doc__);p.add_argument("qs300_zip",type=pathlib.Path)
 p.add_argument("--output",type=pathlib.Path,default=pathlib.Path("reports/qs300_h8_part_state_slot_audit.json"))
 a=p.parse_args();rom=load_rom(a.qs300_zip);r=rom[ROUTINE_OFFSET:ROUTINE_OFFSET+len(ROUTINE_BYTES)]
 if r!=ROUTINE_BYTES: raise ValueError("H8 part-state slot routine bytes do not match")
 d=hashlib.sha1(r).hexdigest()
 if d!=ROUTINE_SHA1: raise ValueError("H8 part-state slot routine SHA-1 mismatch")
 table=rom[TABLE_OFFSET:TABLE_OFFSET+TABLE_ENTRIES];rev=rom[REVERSE_TABLE_OFFSET:REVERSE_TABLE_OFFSET+TABLE_ENTRIES]
 if len(table)!=TABLE_ENTRIES or len(rev)!=TABLE_ENTRIES: raise ValueError("Part-state lookup table truncated")
 if sorted(table)!=list(range(TABLE_ENTRIES)): raise ValueError("0x38C88 is not a 32-entry permutation")
 if sorted(rev)!=list(range(TABLE_ENTRIES)): raise ValueError("0x38CA8 is not a 32-entry permutation")
 if any(rev[table[i]]!=i for i in range(TABLE_ENTRIES)): raise ValueError("0x38CA8 is not inverse of 0x38C88")
 needle=TABLE_OFFSET.to_bytes(4,"big");refs=[];start=0
 while True:
  found=rom.find(needle,start)
  if found<0:break
  if found>=4:refs.append(found-4)
  start=found+1
 expected=[0x0CA2,0x0CF2,0x0D24,0x133A,0x138E,0x24D0,0xE11A,0xF0CA,0xF3F2]
 if refs!=expected:raise ValueError(f"Unexpected indexed reference sites: {[hex(x) for x in refs]}")
 counts=collections.Counter(table)
 report={"schema":"QS300_H8_PART_STATE_SLOT_AUDIT_V1",
 "rom":{"member":MEMBER,"raw_crc32":CRC32,"raw_sha1":SHA1,"normalization":"MAME ROM_LOAD16_WORD_SWAP"},
 "slot_table":{"offset":f"0x{TABLE_OFFSET:05X}","entries":TABLE_ENTRIES,"sha256":hashlib.sha256(table).hexdigest(),"values":list(table),"is_permutation_0_to_31":True,"counts":{str(v):counts[v] for v in sorted(counts)},"indexed_read_sites":[f"0x{x:05X}" for x in refs]},
 "inverse_table":{"offset":f"0x{REVERSE_TABLE_OFFSET:05X}","sha256":hashlib.sha256(rev).hexdigest(),"is_inverse_of_forward_table":True,"interpretation":"numerically inverse permutation; caller semantics not traced"},
 "selection_routine":{"offset":f"0x{ROUTINE_OFFSET:05X}","length":len(r),"sha1":d,"input":"R0H low nibble","routing_code_source":"SubCPU RAM byte 0x611132, copied to 0x611F03","transform":["R6H = R0H & 0x0F","routing code 0x02 or 0x04: R6H += 0x10","routing code 0x03: R6H = 0x1F","all other routing codes: keep R6H"],"table_load":"R4L = ROM[0x38C88 + R6H]","selected_slot_ram":"0x611561","state_address":f"0x{STATE_BASE:06X} + slot * 0x{STATE_STRIDE:03X}","state_pointer_ram":"0x611558","state_record_index_field":"byte [state_record + 0x10D] = transformed R6H"},
 "interpretation_boundary":"The machine-level index transform and slot address are verified. The higher-level identity of R0H and routing codes 0x02/0x03/0x04 is not assigned to MIDI channel, Program, Voice, Element or another public QS300 concept without tracing the caller."}
 a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
 print(json.dumps({"table_sha256":report["slot_table"]["sha256"],"routine_sha1":d,"indexed_load_sites":len(refs),"inverse_table_verified":True},indent=2));print(f"Wrote {a.output}");return 0
if __name__=="__main__":raise SystemExit(main())
