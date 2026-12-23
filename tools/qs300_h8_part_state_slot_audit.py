#!/usr/bin/env python3
"""Audit QS300 MIDI channel nibble to part-state slot routing."""
from __future__ import annotations
import argparse, collections, hashlib, json, pathlib, zipfile, zlib
MEMBER="xq056e0.ic09"; ROM_SIZE=0x80000
CRC32="FF0ED0F9"; SHA1="be80b5e7c701db708e435c2c825d562cf20a284e"
FWD=0x38C88; REV=0x38CA8; N=32; STATE_BASE=0x60C5AE; STRIDE=0x120
FORWARD_ROUTINE=bytes.fromhex("6a2c006111326aac00611f030c86e60fac024606861058000010ac044606861058000006ac034602f61f0c6c1754177478406a2c00038c886aac006115611754790c012052c47a140060c5ae01006ba4006115586ec6010d")
REVERSE_ROUTINE=bytes.fromhex("5e02a3ec7a060060c5ae19dd0dd417f478406a2c00038ca86eec010d18cc")
CHECKS={
 0x241A:bytes.fromhex("17 74 78 40 6A 28 00 61 11 32"),
 0x2448:bytes.fromhex("78 40 6A 20 00 61 11 32"),
 0x2482:bytes.fromhex("78 40 6A 29 00 61 11 32"),
 0x249E:bytes.fromhex("78 40 6A 2C 00 61 11 32"),
 0x24AC:bytes.fromhex("0C 86 E6 0F"),
}
def load_rom(path:pathlib.Path)->bytes:
 with zipfile.ZipFile(path) as z: raw=z.read(MEMBER)
 if len(raw)!=ROM_SIZE:raise ValueError("SubCPU ROM size mismatch")
 if f"{zlib.crc32(raw)&0xffffffff:08X}"!=CRC32 or hashlib.sha1(raw).hexdigest()!=SHA1:raise ValueError("SubCPU ROM identity mismatch")
 n=bytearray(raw);n[0::2],n[1::2]=raw[1::2],raw[0::2];return bytes(n)
def refs(rom:bytes, offset:int)->list[int]:
 pat=offset.to_bytes(4,"big");found=[];p=0
 while True:
  i=rom.find(pat,p)
  if i<0:break
  if i>=4:found.append(i-4)
  p=i+1
 return found
def main()->int:
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("qs300_zip",type=pathlib.Path)
 ap.add_argument("--output",type=pathlib.Path,default=pathlib.Path("reports/qs300_h8_part_state_slot_audit.json"))
 a=ap.parse_args();rom=load_rom(a.qs300_zip)
 fwd=rom[0x24A0:0x24A0+len(FORWARD_ROUTINE)];rev=rom[0x10260:0x10260+len(REVERSE_ROUTINE)]
 if fwd!=FORWARD_ROUTINE:raise ValueError("forward H8 slot routine mismatch")
 if rev!=REVERSE_ROUTINE:raise ValueError("reverse H8 slot routine mismatch")
 checks=[]
 for pc,expected in CHECKS.items():
  if rom[pc:pc+len(expected)]!=expected:raise ValueError(f"caller queue/status bytes mismatch at {pc:#x}")
  checks.append({"pc":f"0x{pc:05X}","bytes_hex":expected.hex()})
 table=rom[FWD:FWD+N];inverse=rom[REV:REV+N]
 if sorted(table)!=list(range(N)) or sorted(inverse)!=list(range(N)):raise ValueError("slot table is not a 0..31 permutation")
 if any(inverse[table[i]]!=i for i in range(N)):raise ValueError("reverse table does not invert forward table")
 frefs=refs(rom,FWD);rrefs=refs(rom,REV)
 expected_f=[0x0CA2,0x0CF2,0x0D24,0x133A,0x138E,0x24D0,0xE11A,0xF0CA,0xF3F2]
 if frefs!=expected_f:raise ValueError(f"unexpected forward table refs: {[hex(x) for x in frefs]}")
 if rrefs!=[0x10270]:raise ValueError(f"unexpected reverse table refs: {[hex(x) for x in rrefs]}")
 counts=collections.Counter(table)
 report={"schema":"QS300_H8_MIDI_PART_STATE_SLOT_AUDIT_V2",
 "rom":{"member":MEMBER,"raw_crc32":CRC32,"raw_sha1":SHA1,"normalization":"MAME ROM_LOAD16_WORD_SWAP"},
 "queue_context":{"queue_base_ram":"0x611132","read_index_ram":"0x61112C",
 "status_byte_read_pc":"0x241A","status_dest":"R0L","data1_read_pc":"0x2448",
 "optional_data2_read_pc":"0x2482","routing_tag_read_pc":"0x249E",
 "routing_tag_note":"separate queue byte consumed after MIDI status/data bytes"},
 "midi_channel":{"extraction_pc":"0x24AC","instruction":"MOV.B R0L,R6H; AND.B #0x0F,R6H",
 "channel_nibble":"MIDI status byte & 0x0F"},
 "routing_transform":{"tag_0x02_or_0x04":"channel_nibble + 0x10","tag_0x03":"force index 0x1F",
 "other_tags":"channel_nibble"},
 "forward_table":{"offset":f"0x{FWD:05X}","sha256":hashlib.sha256(table).hexdigest(),
 "values":list(table),"is_permutation_0_to_31":True,"value_counts":{str(x):counts[x] for x in sorted(counts)},
 "indexed_read_sites":[f"0x{x:05X}" for x in frefs]},
 "reverse_table":{"offset":f"0x{REV:05X}","sha256":hashlib.sha256(inverse).hexdigest(),
 "is_inverse_permutation":True,"indexed_read_sites":[f"0x{x:05X}" for x in rrefs]},
 "state_record":{"base":f"0x{STATE_BASE:06X}","stride":f"0x{STRIDE:03X}",
 "slot_ram":"0x611561","pointer_ram":"0x611558","stored_channel_index_offset":"0x10D"},
 "interpretation_boundary":"The low nibble of the MIDI status byte is confirmed as the channel nibble. The additional routing tag is a separate queue byte; its public QS300 meaning remains unresolved."}
 a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
 print(json.dumps({"forward_table_sha256":report["forward_table"]["sha256"],"reverse_table_sha256":report["reverse_table"]["sha256"],
 "forward_routine_sha1":hashlib.sha1(fwd).hexdigest(),"reverse_routine_sha1":hashlib.sha1(rev).hexdigest(),
 "queue_checks":len(checks),"forward_refs":len(frefs),"reverse_refs":len(rrefs)},indent=2))
 print(f"Wrote {a.output}");return 0
if __name__=="__main__":raise SystemExit(main())
