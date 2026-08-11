# DR-5 SysEx Protocol Notes

## Status

This document distinguishes captured facts from behavior that still requires a hardware test. The primary captured fixture is `sysex_dumps/backup1.syx`, made with MIDI-OX after restoring `data/backup1.dr5`.

Phase 2 adds physical MIDI I/O, but the hardware workflow sends RQ1 read requests only. It has no DT1 write path.

## Roland message format

The DR-5 uses Roland one-way address-mapped SysEx messages:

```text
F0 41 DEV 65 CMD AA BB CC [DATA...] CHECKSUM F7
```

- `41`: Roland manufacturer ID.
- `DEV`: wire device ID, `0x00` through `0x1f`.
- `65`: DR-5 model ID.
- `CMD`: `0x11` for RQ1 or `0x12` for DT1.
- `AA BB CC`: three-byte 7-bit address.
- `DATA`: DT1 payload, or three-byte size for RQ1.

The displayed DR-5 SysEx device ID is one-based. Displayed ID 10 is transmitted as `0x09`.

## Address arithmetic

Addresses use base 128:

```text
value = AA * 128 * 128 + BB * 128 + CC
```

Captured sequence messages demonstrate rollover. A 242-byte message at `20 7E 56` is followed by `21 00 48`.

## Checksum

The checksum covers address and data for DT1, or address and size for RQ1:

```text
checksum = (128 - (sum(bytes) mod 128)) mod 128
```

The final modulo is important: a zero remainder produces checksum `0x00`, not `0x80`.

Known manual examples covered by tests:

- DT1 input `01 05 01 00` produces `0x79`.
- RQ1 input `02 00 40 00 00 02` produces `0x3c`.

All 312 messages in `backup1.syx` pass this calculation.

## Captured full-dump order

The MIDI-OX stream contains 312 DT1 messages in this order:

1. Sixteen kits, eight messages per kit: 128 messages.
2. Setup: one 24-byte message at `10 00 00`.
3. Chord data: four messages beginning at `30 00 00`, 852 payload bytes.
4. Sequence data: 179 messages beginning at `20 00 00`, 43,192 payload bytes.

Sequence and chord messages use 242-byte payloads except their final messages. The final chord payload is 126 bytes and the final sequence payload is 116 bytes.

The Phase 1 simulated DR-5 regenerates this captured panel dump byte-for-byte from the canonical memory image. That golden test covers message ordering, addresses, block sizes, payloads, checksums, and framing without claiming that the same ordering is required for host-initiated RQ1 transfers.

## Kit blocks

For kit index `kk`, the captured blocks are:

| Address | Bytes | Interpretation |
| --- | ---: | --- |
| `kk 00 00` | 66 | 33 nibble-packed instrument assignments |
| `kk 01 00` | 60 | 30 nibble-packed pitch values |
| `kk 02 1E` | 3 | Track octave shifts |
| `kk 03 00` | 60 | 30 nibble-packed note assignments |
| `kk 04 00` | 33 | Level values |
| `kk 05 00` | 33 | Pan values |
| `kk 06 00` | 33 | Decay/release values centered on `0x40` |
| `kk 07 00` | 6 | Six-character kit name |

Pitch values combine two nibbles, subtract 128, and multiply by ten cents. Octave values `0`, `1`, and `2` represent `-1`, `0`, and `+1`. Decay/release values subtract `0x40`.

## Streaming behavior

MIDI real-time messages such as Active Sensing (`0xfe`) may legally appear between bytes of a SysEx message. The streaming parser ignores real-time bytes without abandoning the partial SysEx message. Other status bytes inside SysEx invalidate the partial message.

## Unresolved hardware questions

The first Phase 2 hardware attempt successfully read the 128 known kit blocks and setup, then timed out at exactly 4,728 of 48,772 bytes when it requested the complete 852-byte chord region in one RQ1. This shows the DR-5 does not answer that oversized request under the tested conditions.

The revised reader uses one RQ1 for every observed response boundary: 128 kit blocks, setup, four chord chunks, and 179 sequence chunks. The resulting 312 RQ1 requests use at most 242 data bytes each and align exactly with the captured 312-message dump map. Hardware retest is pending.

The bounded chord request also received no response. For diagnosis, the Phase 2 UI now skips the remaining chord requests after the configured retry and continues with sequence reads. Such a run is marked incomplete and cannot be serialized or saved as a valid `.dr5x` backup.

The first sequence RQ1 at `20 00 00` with size 242 also received no response on either attempt. Direct address-mapped RQ1 is therefore proven for kits and setup but not for the chord/sequence bulk regions under the tested conditions.

The DR-5 panel exposes `FULL`, `SEQUENCE`, and `SETUP` dump commands. Phase 2 includes a passive receiver for each option. It sends no MIDI, waits indefinitely for the first matching DT1 message so the user has time to operate the panel, then enforces known address continuity, message count, payload length, checksums, and a five-second inter-message stall timeout. A FULL capture must reconstruct the complete canonical image before it can be treated as a backup.

All three passive modes passed their first Windows 10/Roland UM-ONE hardware capture. FULL produced the expected 312 messages and 48,772 payload bytes; SEQUENCE produced the expected 179 messages and 43,192 payload bytes; SETUP produced one 24-byte message. The standalone SEQUENCE and SETUP streams are byte-identical to their corresponding messages in the new FULL capture.

- Whether every observed 242-byte dump boundary is required for RQ1, or only an upper-bound constraint.
- Response-completion behavior for RQ1 requests.
- Required timeout and retry policy with the Roland UM-ONE.
- Minimum reliable delay between messages. Begin write testing at no less than 25 ms.
- Whether writes require the observed 242-byte payload boundary or merely tolerate it.
- Cause of the kit note-assignment discrepancy described in the legacy-format document.
