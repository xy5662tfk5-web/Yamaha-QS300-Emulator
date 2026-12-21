# QS300 SubCPU MEG ROM record pools

Source: normalized QS300 SubCPU ROM `xq056e0.ic09`, whose raw image is CRC32 `FF0ED0F9` / SHA-1 `be80b5e7c701db708e435c2c825d562cf20a284e`. The CPU image is normalized with MAME's `ROM_LOAD16_WORD_SWAP` byte order before examining words.

## Selector lookups and correction of the earlier over-read

The SubCPU loader at approximately `0x019316` reads an index from RAM `0x60004D`, then looks up one byte in ROM at `0x38BD2 + index`. A second path reads `0x60004E` and indexes ROM at `0x38BDF + index`.

The actual table extents are bounded by adjacent code/data references:

| Family | Selector RAM byte | ROM lookup base | Length | SHA-1 | Values |
|---|---:|---:|---:|---|---|
| A | `0x60004D` | `0x38BD2` | 76 bytes | `e87f1177e60bed8ce27f0795bdf2ceaffb654fdb` | record IDs 0–10 |
| B | `0x60004E` | `0x38BDF` | 63 bytes | `d8dc0808911b1be12602e906a4e4438cb826772e` | record IDs 0–10 |

Family B is exactly Family A bytes 13–75: the two lookups are overlapping views of the same ROM byte sequence, not two unrelated 256-entry arrays. An earlier exploratory read of 256 bytes extended past the selector tables into adjacent ROM data and produced a false count of 58 record IDs. That count is superseded; the verified range contains 11 record IDs.

## Record layouts

The loader resolves a record ID to a record base and reads 16-bit big-endian words:

| Family | Record formula | Record size | Word count | Structural partition |
|---|---|---:|---:|---|
| A | `0x70B94 + record_id × 0x90` | 144 bytes | 72 | 45 coefficient words + 27 offset words |
| B | `0x70DD4 + record_id × 0x4C` | 76 bytes | 38 | 28 coefficient words + 10 offset words |

The word-count partitions match the corresponding SubCPU index-list lengths in the firmware: the MEG constant-index and offset-index lists. This is a structural correspondence. Some firmware paths load subsets or apply further conversions; individual word meanings and the complete call flow are not yet assigned.

The two record addressing schemes occupy overlapping physical ROM ranges. They are separate logical layouts used by different loader branches; do not concatenate them into one flat bank.

## Record fingerprints

Each record is independently SHA-1 fingerprinted after H8 word-swap. These hashes allow a local extraction to be checked without placing the coefficient bytes in Git.

### Family A

| Record ID | ROM address | Nonzero words / 72 | SHA-1 |
|---:|---:|---:|---|
| 0 | `0x70B94` | 1 | `6f579b9c8b64cfe732879a6c0898cad8031a2f72` |
| 1 | `0x70C24` | 16 | `70b6ce628b38726e98d1362b001bd4c525dc4fc8` |
| 2 | `0x70CB4` | 16 | `24e41241451176400e426f512f0427363afd7e48` |
| 3 | `0x70D44` | 16 | `02f2448a0efa28fb092f75ad7b290747f89c91ee` |
| 4 | `0x70DD4` | 3 | `961393e2dd95d9d4c963f98c22afabfe25de9b4d` |
| 5 | `0x70E64` | 6 | `1e4cba84126c42d47a127d4ca1ff15a6c10d4b49` |
| 6 | `0x70EF4` | 6 | `3bc3ffe24f2f00b66d84457ea8c8bbad59329fc2` |
| 7 | `0x70F84` | 4 | `25e68bdade2124295cb888fa5d3a7650184de324` |
| 8 | `0x71014` | 0 | `d77ebb25c8471fdd5c726fae9f28626670033d9a` |
| 9 | `0x710A4` | 7 | `25e8bc0c6c69e887f70f65a66bcdc7d19def3adc` |
| 10 | `0x71134` | 15 | `44a6a2e34aa21ec32ee00c68611be0de322422b7` |

### Family B

| Record ID | ROM address | Nonzero words / 38 | SHA-1 |
|---:|---:|---:|---|
| 0 | `0x70DD4` | 1 | `40c028183f1392adc091c5dc1071f861c9e1c342` |
| 1 | `0x70E20` | 3 | `4941dcf13f221e79e49de839bea4e7e770fe7697` |
| 2 | `0x70E6C` | 4 | `12e7389cc912e31f36c69367bab223dd65b837e6` |
| 3 | `0x70EB8` | 2 | `156a9da98b34ebbe5e94aa3038fa52202cd08c45` |
| 4 | `0x70F04` | 4 | `296eb50f6e8e6053606b28a65269006bc02572e3` |
| 5 | `0x70F50` | 3 | `7e70a15aa6ee7f830ba0fed8f89a7904edaa039e` |
| 6 | `0x70F9C` | 2 | `eb5818824b1af812ce8189f79ce0299ea27a3323` |
| 7 | `0x70FE8` | 0 | `ece05370137621ead05fcf468ba546e2dab83c7a` |
| 8 | `0x71034` | 0 | `ece05370137621ead05fcf468ba546e2dab83c7a` |
| 9 | `0x71080` | 3 | `96e926e86a31e27de4d5147450f5802566701b1c` |
| 10 | `0x710CC` | 2 | `dee9926ae07c906f769d22f945e87b924017e06f` |

## Local extractor

Use:

```sh
python3 tools/qs300_meg_record_extract.py "/path/to/qs300.zip"
python3 tools/qs300_meg_record_extract.py "/path/to/qs300.zip" --family A --selector 1 --words
python3 tools/qs300_meg_record_extract.py "/path/to/qs300.zip" --family B --record-id 2 --words
```

The tool checks the raw SubCPU ROM fingerprint, normalizes the word order, validates both selector maps and every record SHA-1, and can print the parsed big-endian 16-bit words for a chosen record. It does not write, copy or upload ROM data. The extracted word values are for local inspection only.

## Evidence boundary

This proves the existence, selector mapping, record boundaries, word counts and fingerprints of two MEG parameter/offset record families. It does not by itself establish the complete run-time effect algorithm, final coefficient conversion, or all call sites. It is not the internal 192-step MEG DSP program dump. Continue to keep source ROMs and extracted coefficient arrays outside the public repository.
