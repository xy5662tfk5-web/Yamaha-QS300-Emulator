# QS300 native disk files and SysEx bank corpus

Date: 2026-12-22

## Confirmed formats from Yamaha's Owner's Manual

The QS300 Disk Mode documentation defines these file types:

- `.Q3V` — All User Voice data; may also be used to load one User Voice, with slots 001–128 and up to 280 Elements.
- `.Q3A` — All Data: songs, phrases, User Patterns, User Voices and chain data.
- `.Q3S` — one Song, including Voice, output-select, play-effect, Pattern/Chord/Tempo track data.
- `.Q3H` — one Phrase; `.Q3P` — one Style; `.ESQ` — one ESEQ Song.

The QS300 operating system uses the filename extension to identify the data type. These file definitions are documented in the QS300 Owner's Manual, Disk Mode section (manual page 200):
https://www.manualowl.com/m/Yamaha/QS300/Manual/152672?page=200

## Native disk files located in this repository

An automated, read-only scan of all 18 top-level ZIP archives found 19 native data files:

| Extension | Files | Meaning |
|---|---:|---|
| `.Q3V` | 4 | Yamaha User Voice files |
| `.Q3A` | 11 | Yamaha All Data files |
| `.Q3S` | 1 | Yamaha single-Song file |
| `.QVB` | 3 | XG-Gold / third-party bank files; exact format not yet documented |

Notable signatures and examples:

- Q3V begins with ASCII `YQ3VIC     V1.00`. Three files are exactly 32,768 bytes; `dance.q3v` is 32,908 bytes and therefore needs a variant/length check.
- Q3A begins with `YQ3ALL     V1.00`. The files also contain nested `KYQ3SNG     V1.00` / `YQ3SNG     V1.00` blocks, consistent with the documented all-data container including multiple Songs.
- Q3S begins with `YQ3SNG     V1.00`.
- The three QVB files are 43,008 bytes each and begin with a voice name rather than a Yamaha Q3* header. Treat these as third-party bank containers until their provenance and record layout are proven.

Reproducible inventory:
- `tools/qs300_native_disk_file_audit.py`
- `reports/qs300_native_disk_file_inventory.json`

The inventory keeps raw binaries out of GitHub's generated report; it records file names, sizes, hashes, signatures, byte previews and printable strings.

## SysEx corpus found in the same repository

The automated scan of eight ZIP archives containing Standard MIDI Files found:

- 1,472 QS300 Normal Voice bulk-dump messages.
- 736 globally distinct 381-byte Voice payloads (SHA-256 deduplicated across the corpus).
- 128 QS300 bulk-dump request messages in `qs_others.zip:qs300req.mid`.
- The 128 requests address every user-voice slot at offsets 0, 0x80, 0x100, ... 0x3F80 (step 0x80).
- The 1,472 message count includes repeated dumps across different collections; it is not a count of distinct voices.

The request messages have the form `43 20 4B 11 aa bb F7` (without the leading F0 stored by SMF SysEx events). The 7-bit address is `(aa << 7) | bb`. The captured request list spans all 128 slots. This is useful both as a reproducible SysEx request test set and as evidence for the 128-slot User Voice address stride.

The three user-supplied collections `qs_others.zip`, `qs_xstasy_1-4.zip` and `qs_vintage2VC_6-8.zip` contain third-party/User Voice banks. Their accompanying ReadMe files instruct users to load the MIDI file, select Bank 64 (Cakewalk bank 8064) and Patch 1, then use patches 1–32. They are useful test fixtures, not factory-preset definitions.

The file named `qs_factory_1-4.zip` contains only 64 Voice messages (the included MIDI files are Bank 1 and Bank 4); its name must not be treated as proof that it is a complete dump of Yamaha's internal factory preset ROM.

SysEx inventory:
- `tools/qs300_sysex_bank_audit.py`
- `reports/qs300_sysex_bank_inventory.json`

## What this changes for the sound-engine work

The factory ROM Voice table has already been extracted separately: 128 Normal Voice records from SubCPU ROM offset 0x64094. The Q3V and SysEx files add an independent, real-world User Voice corpus with which to validate our decoder.

Recommended order:

1. Reverse-engineer the native Q3V container and recover its 128 User Voice records.
2. Convert one Q3V record and one SysEx Normal Voice dump to a common typed representation. Compare names, Common fields, Element Switch and all four 80-byte Element parameter blocks.
3. Use the 736 unique SysEx payloads as regression fixtures for Wave Number, note/velocity limits, note shift, detune, filter, level/pan and AEG fields.
4. Only after the user-voice decoder is validated, connect factory ROM Voice records to AWM2 descriptor/key-zone selection and the H8-derived SWP00 register writes.
5. Parse Q3A/Q3S later for the 16-sequencer-part / 8-pattern-part workflow and for voice/output/effect settings carried with Songs.

## Important format boundary

Yamaha documents a fixed 381-byte MIDI bulk-dump payload (61-byte Common plus four 80-byte Element slots). Do not assume that Q3V's 32-KiB on-disk format is simply 128 concatenated 381-byte dumps: that would be 48,768 bytes before headers. The disk format may use compact, fixed-slot or compressed records. The decoder must be established from the bytes, not guessed from the SysEx representation.

The QVB format is not established by Yamaha's QS300 disk-format table; it remains a separate reverse-engineering lead.
