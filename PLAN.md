# BOSS DR-5 Management App Plan

## Objective

Build a reliable modern desktop application for backing up, inspecting, and restoring the user-programmable memory of a BOSS DR-5 over MIDI SysEx. The application will target Windows 10/11 first and macOS second.

The first priority is data safety and transfer reliability. Editing, offline playback, and the integrated manual follow only after backup and restore are proven.

## Confirmed Decisions

- Language and build: C++20 and CMake.
- Application framework: JUCE 8.
- Initial platform: Windows 10 and Windows 11.
- Second platform: macOS.
- Initial reference MIDI interface: Roland UM-ONE USB MIDI interface.
- Restore policy: save and validate a fresh device backup before writing user data.
- Legacy compatibility: import and export Dr5Doc `.dr5` files.
- New backup format: add a versioned, checksummed format while preserving the raw device data.
- Manual: author a new HTML reference from extracted facts. Do not reproduce the scanned manuals as the application manual.
- Illustrations: prefer original photographs or newly created illustrations based on the physical device. Confirm rights before distributing any third-party image.
- Delivery: each implementation phase is developed on its own branch and submitted as a pull request for review.

## Repository Evidence

The repository contains:

- Dr5Doc 1.49b and its MIDI DLL in `old-app/`.
- Dr5Doc screenshots in `original-ui/`.
- Eight 52,933-byte legacy backups and the preset-kit table in `data/`.
- The DR-5 owner's manual, user guide, and a reference photograph in `hardware-info/`.
- A MIDI-OX full dump of the device after restoring `data/backup1.dr5` in `sysex_dumps/backup1.syx`.

### Confirmed SysEx dump properties

`sysex_dumps/backup1.syx` contains 312 valid DT1 messages:

- Roland manufacturer ID: `0x41`
- Transmitted device ID: `0x09` (displayed DR-5 SysEx ID 10)
- Model ID: `0x65`
- Command: DT1, `0x12`
- Checksum failures: zero
- Total payload data: 48,772 bytes

| Region | Messages | Payload bytes |
| --- | ---: | ---: |
| 16 user kits | 128 | 4,704 |
| Setup | 1 | 24 |
| Sequences | 179 | 43,192 |
| Chords | 4 | 852 |

Each kit has 294 bytes split across eight address blocks:

| Relative address | Bytes | Content |
| --- | ---: | --- |
| `kk 00 00` | 66 | Instrument assignments |
| `kk 01 00` | 60 | Pitch parameters |
| `kk 02 1E` | 3 | Track octave shifts |
| `kk 03 00` | 60 | Note assignments |
| `kk 04 00` | 33 | Levels |
| `kk 05 00` | 33 | Pan |
| `kk 06 00` | 33 | Decay/release |
| `kk 07 00` | 6 | Kit name |

### Confirmed legacy file relationship

The sequence, chord, and setup payloads in `backup1.syx` match the corresponding bytes in `backup1.dr5` exactly. Dr5Doc transforms only the kit representation.

```text
backup1.dr5 =
    16 expanded kit records        8,864 bytes (16 x 554)
  + sequence SysEx payloads       43,192 bytes
  + chord SysEx payloads             852 bytes
  + setup length byte, 0x18            1 byte
  + setup SysEx payload               24 bytes
                                ----------------
                                   52,933 bytes
```

`data/Preskits.ptk` is 48 records of 554 bytes, confirming the Dr5Doc kit record size.

## Remaining Research

The new SysEx dump is sufficient to start the combined protocol/core phase. There is no blocker to beginning implementation. The remaining research becomes test-driven work within that phase:

- Map the reversible conversion between a 294-byte hardware kit and a 554-byte Dr5Doc kit record.
- Hardware-validate the exact Dr5Doc RQ1 workflow now recovered from VM traces, including the `01 00 00` sequence/chord bulk triggers and readiness probes.
- Confirm the 2,000 ms inactivity timeout and one-retry policy under disconnect and repeat-read tests; unrelated MIDI and Active Sensing behavior is already covered by deterministic tests.
- Measure or conservatively establish inter-message delays. A `.syx` file contains no timing information.
- Determine whether the DR-5 requires the exact observed 242-byte sequence/chord chunking for writes. Use that chunk size initially.
- Verify the checksum behavior mentioned as incorrect in the original manual against the known-good dump and hardware.
- Explain the observed kit note-assignment discrepancy: after restoring `backup1.dr5`, the hardware dump differs in 135 note values across 14 kits while every other decoded field agrees. Determine whether this is DR-5 normalization, a Dr5Doc restore limitation, or another legacy representation rule.
- Capture further Dr5Doc traffic in the VM only if hardware evidence leaves another behavior ambiguous.

## Architecture

```text
JUCE desktop UI
  -> Application services
      -> Backup and restore safety workflow
      -> DR-5 protocol session state machine
          -> Roland SysEx codec
          -> Abstract MIDI transport
      -> Canonical DR-5 memory image
      -> File codecs
          -> Legacy .dr5
          -> Raw .syx
          -> Versioned .dr5x archive
```

### Core design requirements

- Keep protocol, file formats, and domain models independent from the GUI.
- Treat the hardware memory representation as canonical.
- Preserve raw data alongside decoded fields.
- Keep MIDI callbacks short; enqueue incoming data and process it away from the callback.
- Model transfers as explicit state machines with timeout, retry, cancellation, progress, and trace events.
- Inject the transport and clock so protocol tests use deterministic simulators rather than real delays.
- Make backup writes atomic and validate the saved file before reporting success.
- Do not let editing or preview dependencies enter the transfer core.

### Proposed source layout

```text
CMakeLists.txt
cmake/
docs/
  protocol/
  file-formats/
src/
  app/
  domain/
  files/
  protocol/
  transport/
  ui/
tests/
  fixtures/
  unit/
  integration/
```

## Phase 1: Protocol, File Formats, and Headless Core

Branch: `phase/01-protocol-core`

Status: complete and merged.

This combines the original research and simulator phases.

### Deliverables

- CMake/JUCE project scaffolding for Windows 10/11.
- Roland SysEx message parser and builder.
- RQ1 and DT1 codecs, checksum validation, and 7-bit address arithmetic.
- Parser for concatenated `.syx` streams.
- Canonical memory image for kits, setup, sequences, and chords.
- Legacy `.dr5` parser and serializer.
- Reversible hardware-kit/Dr5Doc-kit conversion.
- Deterministic simulated MIDI transport and simulated DR-5.
- Headless CLI commands for inspecting and validating `.syx` and `.dr5` files.
- Protocol and legacy-format documentation.
- Unit, golden-file, and simulated-transfer tests.

### Acceptance gates

- All 312 messages in `backup1.syx` parse and pass checksum validation.
- The decoded regions match the confirmed counts and lengths in this plan.
- All supplied `.dr5` fixtures parse without errors.
- Every supplied `.dr5` file survives parse -> serialize with byte-identical output.
- `backup1.syx` and `backup1.dr5` agree for setup, sequence, chord, and all non-note kit fields; the 135 observed kit note-value differences remain an explicit regression fixture until targeted hardware evidence resolves them.
- Simulator tests cover partial SysEx delivery, unrelated MIDI, Active Sensing, timeouts, duplicates, malformed messages, cancellation, and disconnects.
- CI or the documented local test command configures, builds, and passes from a clean checkout.

## Phase 2: Windows Read-Only Backup MVP

Branch: `phase/02-windows-backup`

Status: complete. Windows 10/Roland UM-ONE connection, passive dumps, repeated host-initiated backups, wrong-ID timeout, brief interruption recovery on both MIDI directions, sustained-interruption failure, atomic saving, and canonical repeatability have passed. Four host-initiated archives and the passive FULL capture have identical embedded SysEx SHA-256. Phase 2 contains no DT1 write path.

### Deliverables

- JUCE desktop application for Windows 10/11.
- MIDI input/output discovery and selection.
- SysEx device ID selection with displayed-ID/transmitted-ID handling.
- Connection test and useful diagnostics.
- Complete-system download with region and overall progress.
- Timestamped, atomic backup saving.
- Import/export for `.syx` and `.dr5`.
- Initial versioned `.dr5x` archive with manifest and hashes.
- Read-only summary of backup contents.
- Exportable transfer trace.

### Hardware acceptance gates

- The Roland UM-ONE opens reliably for input and output.
- Repeated reads of an unchanged DR-5 produce equivalent canonical images.
- A prototype download compares exactly with the MIDI-OX reference where device state is unchanged.
- Disconnect, wrong-device-ID, timeout, and save-failure paths produce safe actionable errors.
- This phase sends no DT1 write data to the DR-5.

## Phase 3: Safe Restore MVP

Branch: `phase/03-safe-restore`

### Deliverables

- Restore preflight and archive validation.
- Mandatory fresh safety backup before any restore.
- Small-region writes before complete-system restore.
- Conservative 242-byte DT1 chunks and configurable pacing, initially at least 25 ms.
- Cancellation only at safe message boundaries.
- Automatic read-back and byte-level verification.
- Recovery instructions that include restoring the safety backup and, if necessary, factory reset.
- Persistent audit trace for successful and failed restores.

### Hardware progression

1. Write and restore one expendable setup parameter or user-kit value.
2. Write and restore an expendable kit.
3. Write and restore an expendable pattern/song area.
4. Test interrupted-write recovery.
5. Restore a complete known backup and verify it with a new complete read.

### Acceptance gates

- No write begins unless the preflight and safety backup succeed.
- Every successful write passes read-back verification.
- A failed or interrupted restore retains a valid recovery backup and trace.
- The user can recover via safety backup or documented factory-reset workflow.

This phase completes the minimum viable product.

## Phase 4: Inspector, Diff, and Editing

Branch: `phase/04-inspector-editor`

### Deliverables

- Structured kit, setup, song, pattern, and chord views.
- Backup-to-backup diff.
- Kit and setup editing first.
- Song and pattern editing only after their formats and constraints are fully validated.
- Validation that prevents values the DR-5 cannot represent.
- Explicit preview of changes before writing.

### Acceptance gates

- Read-only views agree with Dr5Doc screenshots and known device state.
- Every edit round-trips without unintended changes elsewhere in the memory image.
- Invalid edits cannot be serialized or sent.

## Phase 5: macOS Port

Branch: `phase/05-macos`

### Deliverables

- macOS build, packaging, permissions, and device discovery.
- Hardware tests with a compatible Roland UM-ONE connection.
- Cross-platform backup-file compatibility tests.

### Acceptance gates

- The Windows and macOS builds decode and serialize identical fixtures identically.
- Complete backup and verified restore pass on macOS hardware.
- Platform-specific MIDI callback behavior is covered by tests or documented handling.

## Phase 6: Offline Playback and HTML Reference

Branch: `phase/06-preview-manual`

### Deliverables

- Pattern conversion to JUCE MIDI sequences.
- Offline tempo, loop, mute, solo, and track inspection.
- A clearly labeled preview sound source that does not imply exact DR-5 sound emulation.
- Newly authored, searchable HTML reference content.
- Original photographs or newly created illustrations with documented provenance.
- Contextual links from application controls to reference topics.

### Acceptance gates

- Preview timing and event interpretation pass fixture-based tests.
- Reference content is technically reviewed against the source manuals.
- No manual scan or third-party image is redistributed without confirmed permission.

## User Involvement

Most Phase 1 work requires no hardware interaction. User involvement begins near the end of Phase 1 or during Phase 2:

- A short read-only connection and full-backup session on Windows 10 using the Roland UM-ONE.
- Repeated backup and disconnect/error testing during Phase 2.
- Selection of expendable memory and supervised write tests during Phase 3.
- A complete restore and read-back verification after smaller writes succeed.
- Access to a Mac and compatible MIDI interface during Phase 5.
- Review of terminology, workflow, and newly authored manual content.

Do not factory-reset the device solely to create a fixture. If a factory reset is performed for another reason, capture a complete SysEx dump before restoring user data.

## Pull Request Policy

Each phase is completed on its named branch and submitted as a pull request. A phase PR must include:

- A concise scope and architecture summary.
- Tests added and exact commands run.
- Test results and supported platforms.
- Fixture or protocol discoveries made during the phase.
- Known limitations and deferred work.
- Hardware test steps and results when applicable.
- Documentation updates required to keep this plan accurate.

Do not merge a phase until its acceptance gates pass or any explicit exception is reviewed and recorded.
