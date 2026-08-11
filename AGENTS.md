# Repository Agent Guidance

## Mission and Priorities

Build a safe, testable BOSS DR-5 backup and restore application. Use this priority order when making tradeoffs:

1. Preserve user data and device recoverability.
2. Correctly implement and verify the hardware protocol.
3. Maintain byte-compatible legacy file support.
4. Provide clear diagnostics and predictable workflows.
5. Add editing, playback, and visual polish only after transfer reliability.

Read `README.md` and `PLAN.md` before making changes. Treat `PLAN.md` as the current roadmap and acceptance specification.

## Technology Baseline

- Use C++20.
- Use CMake as the only required project generator.
- Use JUCE 8 for MIDI I/O, the desktop application, and future audio preview.
- Support Windows 10/11 first and macOS second.
- Keep protocol and file-format code independent of JUCE GUI classes.
- Use the Roland UM-ONE as the initial hardware reference interface without hard-coding behavior to that device.

Do not introduce another framework or runtime without documenting why existing facilities are insufficient.

## Architecture Boundaries

- `domain`: canonical DR-5 memory types and validation; no GUI or physical MIDI dependencies.
- `protocol`: Roland/DR-5 SysEx, addresses, checksums, messages, and transfer state machines.
- `transport`: abstract MIDI transport plus JUCE and simulated implementations.
- `files`: `.syx`, legacy `.dr5`, and versioned archive codecs.
- `ui`: presentation and user interaction only; do not implement protocol rules here.
- `app`: orchestration of user workflows and safety policy.

MIDI callbacks must not parse whole transfers, perform file I/O, sleep, or update UI components directly. Copy or enqueue incoming data and process it on an appropriate worker.

Inject clocks, timers, and transports into protocol sessions. Tests must not depend on real MIDI devices or wall-clock sleeps.

## Canonical Data and Fixtures

- Treat hardware memory/SysEx payloads as the canonical representation.
- Treat the legacy `.dr5` layout as a compatibility codec, not the domain model.
- Preserve raw region bytes even when decoded views are available.
- Never modify files under `data/`, `sysex_dumps/`, `old-app/`, `original-ui/`, or `hardware-info/` in place unless the task explicitly calls for updating a source artifact.
- Tests that write files must use temporary paths or copies.
- Keep golden fixtures small where possible. Reference existing large fixtures rather than duplicating them.
- Record fixture hashes when they are used as compatibility baselines.

Known baseline facts from `backup1.syx` and `backup1.dr5` are documented in `PLAN.md`. If implementation evidence contradicts them, add a failing regression test, verify the evidence, and update the documentation in the same pull request.

## Hardware Safety Rules

- Read-only behavior is the default until the safe-restore phase.
- Never add an implicit device write as part of probing, opening a port, inspecting a file, or previewing data.
- Never conduct a hardware write test without the user knowingly present and an agreed destructive test target.
- Before any restore, validate the source and create, persist, reopen, and validate a fresh complete safety backup.
- Refuse to write if the device identity, selected ports, device state, archive, or safety backup is uncertain.
- Require the DR-5 to be stopped before transfer.
- Begin with the observed 242-byte DT1 data chunks and conservative pacing of at least 25 ms. Change this only with captured evidence and tests.
- Cancel only between complete SysEx messages or at another proven safe boundary.
- Read back every written region and compare it with the intended canonical bytes.
- Preserve a diagnostic trace and recovery backup after both successful and failed restores.
- Factory reset is a recovery option, not a substitute for a safety backup.

Any code path capable of sending DT1 messages must be visually and structurally distinct from read-only RQ1 operations and covered by tests.

## Testing Requirements

Working code and passing tests are required at every stage, not deferred to the end of a phase.

For each behavior change:

1. Add or update the smallest relevant automated test.
2. Confirm the test fails for the missing or incorrect behavior when practical.
3. Implement the change.
4. Run focused tests during development.
5. Run the full documented suite before committing and before opening or updating the phase PR.

Required test categories include:

- SysEx framing and streaming parser tests.
- Roland checksum known-answer and corruption tests.
- Three-byte 7-bit address arithmetic and rollover tests.
- Displayed device ID versus transmitted ID tests.
- Partial, combined, malformed, and unrelated MIDI input tests.
- Active Sensing interleaving tests.
- Timeout, retry, cancellation, duplication, reordering, and disconnect tests.
- `.syx` parse and serialize tests.
- Legacy `.dr5` golden parse -> serialize byte-identity tests for every supplied backup.
- Canonical equivalence tests between `backup1.syx` and `backup1.dr5`.
- Atomic-save and simulated storage-failure tests.
- Restore preflight, backup-before-write, and read-back verification tests before enabling hardware writes.

Tests must be deterministic. Do not fix timing tests by increasing arbitrary sleeps.

A phase is not complete when tests are skipped, known failures are ignored, or only the developer's local machine can run the suite. If an unavoidable hardware-only check remains, automate everything around it and document the exact manual procedure and result.

## Git and Pull Request Workflow

- Do not implement a phase directly on `main`.
- Use the phase branches named in `PLAN.md`; use a focused `fix/`, `docs/`, or `chore/` branch for work outside a phase.
- Start from an up-to-date, clean base. Preserve unrelated user changes if the worktree is not clean.
- Keep commits cohesive and describe the behavior or evidence they add.
- Do not commit generated build trees, local settings, device logs containing unrelated data, or temporary files.
- Do not force-push shared branches or rewrite published history unless the user explicitly requests it.
- Do not merge the pull request on the user's behalf unless explicitly asked.

When a phase meets its acceptance gates:

1. Run the complete test and build commands from a clean configuration.
2. Update `PLAN.md`, protocol documents, and user-facing documentation as needed.
3. Review the diff for accidental fixture or generated-file changes.
4. Commit the intended scope.
5. Push the phase branch.
6. Open a pull request for review.

The PR description must state:

- Scope and important design decisions.
- Tests and exact commands run.
- Results and tested operating systems.
- Hardware interface and procedure when hardware was involved.
- Data-format or protocol discoveries.
- Safety behavior and recovery path for any write-capable change.
- Known limitations and explicitly deferred work.

If credentials, permissions, hardware, or a required review prevent pushing or opening a PR, stop after preserving the completed local work and report the exact blocker. Do not claim the phase is complete or reviewed.

## Documentation and Manual Content

- Write an original HTML reference based on verified technical facts from the manuals and hardware tests.
- Do not copy substantial manual text or embed scanned pages into the application.
- Prefer original device photographs or newly created illustrations.
- Record the source and permission status of every distributed image.
- Clearly distinguish verified behavior, inference, and unresolved questions in protocol documentation.
- Update documentation in the same change that alters a file format, protocol behavior, safety rule, build command, or user workflow.

## Definition of Done

A change is done only when:

- It respects the architecture and hardware safety rules.
- Relevant automated tests exist and pass.
- The full suite passes, or an explicit documented platform limitation is reviewed.
- Build and test commands are reproducible from the repository.
- Errors are actionable and do not leave ambiguous device or file state.
- Documentation matches the implementation.
- No unrelated files or user changes are included.
- The applicable phase acceptance gates in `PLAN.md` are satisfied.
- Phase work is pushed and represented by a reviewable pull request, unless an external blocker is reported.
