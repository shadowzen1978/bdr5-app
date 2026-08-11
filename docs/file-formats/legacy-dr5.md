# Legacy Dr5Doc `.dr5` Format

## File layout

Every supplied complete backup is exactly 52,933 bytes with no magic signature, version, or whole-file checksum.

| Offset | Size | Content |
| --- | ---: | --- |
| `0x0000` | 8,864 | Sixteen 554-byte Dr5Doc kit records |
| `0x22A0` | 43,192 | Sequence SysEx payload bytes |
| `0xCB58` | 852 | Chord SysEx payload bytes |
| `0xCEAC` | 1 | Setup length byte, `0x18` |
| `0xCEAD` | 24 | Setup SysEx payload bytes |

Sequence, chord, and setup bytes from `backup1.dr5` match the corresponding payloads in `backup1.syx` exactly. Dr5Doc changes only the kit representation.

## Kit record layout

| Offset | Size | Content |
| --- | ---: | --- |
| 0 | 7 | Pascal `ShortString[6]` kit name |
| 7 | 33 | Combined 8-bit instrument assignments |
| 40 | 33 | Level values |
| 73 | 33 | Pan values |
| 106 | 60 | Thirty little-endian signed 16-bit pitch values in cents |
| 166 | 6 | Three little-endian signed 16-bit octave shifts |
| 172 | 66 | Thirty-three little-endian signed 16-bit decay/release values |
| 238 | 60 | Thirty little-endian signed 16-bit note values |
| 298 | 256 | Pascal `ShortString[255]` containing 180 characters of uppercase hexadecimal note-nibble text and zero padding |

The 180-character string contains 60 two-digit values separated by spaces. It duplicates the thirty decoded note values as upper and lower nibbles. The parser verifies that both representations agree.

The preset-kit file `data/Preskits.ptk` consists of 48 records in this same 554-byte layout.

## Conversion rules

- Instrument numbers combine or split pairs of nibbles.
- Pitch: `legacy cents = (combined wire byte - 128) * 10`.
- Octave: `legacy value = wire value - 1`.
- Decay/release: `legacy value = wire value - 0x40`.
- Levels and pan copy directly.
- Names copy as six ASCII bytes.
- Notes combine or split pairs of nibbles and are mirrored into the fixed-capacity text field.

When reading and rewriting an existing file, the codec retains the original kit record as a template so redundant Dr5Doc display data and reserved bytes remain byte-identical.

## Restored note-assignment discrepancy

The hardware dump was captured after `backup1.dr5` had been restored. Nevertheless, its kit note-assignment blocks differ from the values stored in the legacy file:

- 135 of 480 note values differ.
- Fourteen of sixteen user kits are affected.
- Kits U11 and U12 agree completely.
- All other known kit fields agree.
- Setup, sequence, and chord regions agree byte-for-byte.

This is preserved as a regression fact, not normalized away. A targeted read/write hardware test is required to determine whether the difference comes from DR-5 normalization, a Dr5Doc restore behavior, or an additional mapping not represented in the file.

## Validation policy

The codec rejects:

- Files that are not exactly 52,933 bytes.
- Kit strings with invalid fixed lengths or malformed hexadecimal text.
- Values outside the documented encoded ranges.
- Inconsistent duplicated note data.
- Canonical images with incorrect region sizes.

All eight supplied `.dr5` fixtures currently pass parse and byte-identical serialize tests.
