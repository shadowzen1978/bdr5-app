# Versioned `.dr5x` Backup Format

## Purpose

`.dr5x` is the application's safe, self-validating backup format. Version 1 preserves a complete canonical DR-5 SysEx stream rather than only decoded fields, so the original device bytes remain available for validation and future codecs.

## Version 1 layout

| Offset | Size | Content |
| --- | ---: | --- |
| 0 | 8 | ASCII magic `BDR5X01` followed by line feed |
| 8 | 4 | Little-endian JSON manifest length |
| 12 | 4 | Little-endian SysEx payload length |
| 16 | variable | UTF-8 JSON manifest |
| following | variable | Concatenated complete-dump SysEx messages |

The compact JSON manifest records:

- format identifier and version;
- UTC creation time;
- displayed DR-5 SysEx device ID;
- payload type and byte length;
- lowercase SHA-256 of the complete SysEx payload.

## Validation

An archive is accepted only when its magic, total length, version, payload metadata, SHA-256, SysEx framing, Roland checksums, complete message map, and canonical region sizes all validate. A single changed payload byte is rejected.

The serializer regenerates the captured 312-message dump layout from the canonical image. It does not include a device-write script or timing instructions.

## Save policy

The application writes a sibling `.partial` file, flushes it, reopens it, verifies every byte, and then renames it to the final timestamped name. It refuses to overwrite an existing final or partial file. Any write, reopen, verification, or rename failure removes the partial file and leaves no apparently successful backup.
