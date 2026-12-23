# QS300 Q3V full-bank layout — verified sections and open mapping

Date: 2026-12-22

## Scope

This note covers the 32-KiB `.Q3V` full User Voice bank image with the header `YQ3VIC     V1.00`. It does not claim to decode single-Voice load-only files or the 32,908-byte `dance.q3v` variant.

## Verified file sections

| File offset | Size | Count / record size | What is established |
|---:|---:|---|---|
| `0x0000` | `0x0080` | Header / reserved | Begins with ASCII `YQ3VIC     V1.00` |
| `0x0080` | `0x0800` | 128 × 16 bytes | Per-slot extension bytes; meaning remains opaque |
| `0x0880` | `0x1E80` | 128 × 61 bytes | Common records; exact byte-for-byte match to Yamaha 381-byte SysEx Common blocks |
| `0x2700` | `0x5780` | 280 × 80 bytes | Candidate Element pool; raw 80-byte blocks match Yamaha SysEx Element blocks |
| `0x7E80` | `0x0180` | 128 × 3 bytes | Per-slot trailer; meaning remains opaque |

The offsets are internally contiguous:
- `0x80 + 128×16 = 0x880`
- `0x880 + 128×0x3D = 0x2700`
- `0x2700 + 280×0x50 = 0x7E80`
- `0x7E80 + 128×3 = 0x8000`

## Validation against independent SysEx data

The 61-byte Common blocks at `0x880 + slot×0x3D` are exact matches to Yamaha Normal Voice SysEx payloads.

The 80-byte Element records in the candidate pool are also found byte-for-byte in the 280-slot region. This confirms the Element field representation is compatible with the documented MIDI Voice Element layout.

For the inspected full-bank files, the sum of active Element Switch bits is:
- `EIGVOICE.Q3V`: 270 active Elements
- `Gospel.q3v`: 279 active Elements
- `BB2000.q3v`: 269 active Elements

These counts fit Yamaha's documented 280-element maximum.

## What is not yet decoded

The two per-slot side regions are not yet interpreted as Element pointers:

- The 16-byte row does not expose pool indices as straightforward 8-bit or 16-bit values.
- The 3-byte trailer is not a direct list of the observed pool slot indices.
- Identical Common records can have the same 16-byte row but different 3-byte trailers in different Q3V files. For example, the same `Dark Pad` Common and extension row appears in EIGVOICE and BB2000, but the trailer bytes differ.
- Some exact Element byte sequences appear in multiple pool slots. A byte-search result can therefore have more than one candidate slot and cannot alone establish which pool record the original file references.

Therefore a standalone `Voice → Element pool slot` mapping is not yet proven. Do not pick the first byte-search match and present it as the Q3V reference.

## Implemented structural reader

The C++ `Q3VBankImage` reader validates the 32-KiB header and section boundaries, extracts:
- 128 raw Common records and the decoded name/category/Element Switch/Voice Level fields;
- 280 raw 80-byte Element pool records and basic Wave Number/key/velocity fields;
- the 16-byte per-slot extension and 3-byte trailer unchanged.

It deliberately does not assign pool Elements to Voices. The next reverse-engineering task is to decode the slot-to-pool association, then add a fully linked `Q3VVoiceBank` importer and compare all 128 Voices with corresponding SysEx dumps.

## Reproducible sources in the repository

- `tools/qs300_q3v_reverse_audit.py`
- `reports/qs300_q3v_reverse_audit.json`
- `tools/qs300_native_disk_file_audit.py`
- `reports/qs300_native_disk_file_inventory.json`
- C++ reader: `include/qs300/q3v_bank_image.hpp`, `src/q3v_bank_image.cpp`

## Improved SysEx-assisted cross-check (2026-12-23)

The reverse audit now deduplicates MIDI dumps by their 381-byte Voice payload hash and evaluates every unique payload variant sharing a Q3V Common block. For each Q3V slot it reports the variant with the largest number of active 80-byte Element records found exactly on 80-byte boundaries in the 280-record pool. The report keeps the candidate pool slot list for every exact byte match, including duplicates.

This corrects a limitation of the first probe: it iterated over every MIDI dump, including repeated payloads and alternate payload variants with the same Common block, and it reported a miss for an early variant even when a later variant for that same Common block matched the pool. On the locally available User Voice MIDI corpus, the EIGVOICE bank has an exact Common match for all 128 slots and the best-matching payload variant accounts for all 270 active Elements (270/270). The repository-wide audit will refresh this metric against the complete ZIP corpus.

This remains a **content match**, not a recovery of the Q3V's physical pointer encoding. Where an identical 80-byte Element occurs in multiple pool slots, the exact sample/parameter content is known but the original slot identity remains ambiguous. The 16-byte extension and 3-byte trailer are retained in the per-slot report but remain semantically undecoded.

## Bank-wide Element pool assignment experiment (2026-12-23)

The reverse audit now performs a global one-to-one assignment after matching each
Q3V Common record to its best exact SysEx Voice candidate. This addresses a
specific ambiguity: identical 80-byte Element records can occur in more than
one pool slot, so an independent first-match lookup is not sufficient.

For each active Element with one or more exact raw pool matches, the audit
constructs a bipartite graph (Voice Element instances ↔ pool slots) and finds
a maximum matching, with each pool slot usable at most once. It then tests
whether the assignment is unique under that constraint by forbidding each
selected edge in turn and checking whether a full matching still exists.

The preliminary EIGVOICE result is especially strong:

- 128/128 Common records matched to SysEx candidates.
- 270/270 active Elements have exact raw pool content matches.
- A one-to-one assignment exists for all 270 active Elements.
- The one-to-one assignment is complete, but it is **not unique**: the current
  candidate graph still permits 17 alternative assignments. The selected
  `resolved_pool_slot` values are one deterministic valid assignment, not proof
  of Yamaha's original per-Element pointer values.
- 10 of the 280 candidate pool slots remain unused.

This does **not** prove that Yamaha's on-disk pointer encoding has been decoded.
It establishes a reproducible, complete one-to-one content assignment for
EIGVOICE using an independently captured SysEx corpus. It does not yet recover
the original ordering among byte-identical duplicate pool records. The
assignment is only as complete as the matching SysEx variants available for
each Common record. BB2000 and Gospel
have incomplete candidate coverage in the current corpus and must remain
partially unresolved.

The generated JSON now records resolved_pool_slot for assigned Elements and
a global_pool_assignment validation summary. This is a research/import aid;
it is not yet a generic standalone Q3V pointer decoder and is not yet wired to
the live audio renderer.
