# Phase 2 Roland UM-ONE Read-Only Test

## Safety boundary

This procedure is read-only. The Phase 2 application can send Roland RQ1 (`0x11`) requests but has no control or service that constructs DT1 (`0x12`) writes. Stop DR-5 playback before testing. Do not use the VM or another MIDI program at the same time.

## Preparation

1. Confirm `data/backup1.dr5` and `sysex_dumps/backup1.syx` remain available as recovery/reference fixtures.
2. Connect UM-ONE **TO MIDI OUT** to the DR-5 MIDI OUT and UM-ONE **TO MIDI IN** to the DR-5 MIDI IN.
3. Start the DR-5, stop song/pattern playback, and note its displayed SysEx device ID. The known fixture used displayed ID 10.
4. Build and launch the Debug application as described in `README.md`.

## Connection test

1. Select the UM-ONE input and output entries. Do not select a synth or Windows software port with a similar name.
2. Select the displayed DR-5 SysEx ID; the app converts it to the one-lower transmitted ID.
3. Check **I confirm the DR-5 is stopped**, connect, then choose **Test connection**.
4. Pass condition: the app receives and validates the complete 24-byte setup response.
5. For the wrong-ID check, disconnect, select a different ID, reconnect, and repeat. Pass condition: an actionable timeout occurs and no file is created.

## Complete backup and repeatability

Both panel-initiated and host-initiated complete-backup paths have passed on Windows 10 with the Roland UM-ONE. The steps remain here as the repeatable regression procedure.

1. In the app, select panel dump type `FULL` and choose **Receive device dump**.
2. Choose a new timestamped `.syx` path. The app is now passively armed and has sent no MIDI.
3. On the DR-5, select its dump command, choose `FULL`, and execute it.
4. Pass condition: all 312 DT1 messages and 48,772 payload bytes arrive; the stream validates as a complete canonical image; the `.syx` is reopened, verified, and atomically committed.
5. Export the timestamped transfer trace. Its header records UTC start/export times and its events use relative milliseconds.
6. Repeat twice without changing the DR-5. Compare the three `.syx` files byte-for-byte and with `sysex_dumps/backup1.syx` when device state is unchanged.

Test the reproduced host-initiated workflow next:

1. Restore the correct ID and choose **Download & save backup**.
2. Select a new timestamped `.dr5x` path. Do not select an existing file.
3. Pass condition: all 133 requests complete, progress reaches 100%, and the saved archive reopens and validates. The request order is readiness, 128 kit blocks, one sequence bulk trigger, readiness, one chord bulk trigger, and setup.
4. Export the transfer trace and a `.syx` copy.
5. Without changing the DR-5, repeat the complete backup twice more.
6. Validate all three archives with the CLI. Their creation timestamps may differ; their embedded SysEx payloads and canonical images must be identical.
7. If the current device state is still the restored `backup1.dr5` state, compare the exported `.syx` with `sysex_dumps/backup1.syx`. Record exact equality or characterize differences by region.

## Disconnect test

1. Start another download to a new path.
2. Disconnect one UM-ONE MIDI cable during the sequence region.
3. Pass condition: the operation times out with a safe error, the final `.dr5x` file does not exist, and no `.partial` file remains.
4. Reconnect and confirm a subsequent connection test succeeds.

## Results to record

- Windows version and app commit.
- UM-ONE input/output names shown by JUCE.
- Displayed device ID.
- Connection-test result.
- Duration and result of each complete read.
- SHA-256 of each embedded SysEx payload or exported `.syx`.
- Reference comparison result.
- Wrong-ID and disconnect error text.
- Exported trace paths, with any unrelated personal MIDI traffic removed before sharing.

## Results log

### 2026-08-10 - Initial connection gate

- Platform: Windows 10.
- Interface: Roland UM-ONE, selected for both MIDI input and output.
- App baseline: Phase 2 commit `d779410`.
- Result: pass. The app reported `Connection test passed: received the complete 24-byte setup block.`
- This verifies physical port opening, displayed-to-wire device-ID handling for the selected ID, RQ1 transmission, DT1 parsing/checksum validation, and setup response completion.
- First complete-backup attempt: safely failed at 10% after all kits and setup completed. The DR-5 did not answer a single 852-byte chord RQ1, establishing that the initial whole-region request was not accepted under the tested conditions. No final or partial backup was committed.
- A bounded 242-byte chord request at `30 00 00` also received no response on either attempt. The exported trace is `data/DR5-transfer-trace.txt` (local diagnostic artifact).
- The diagnostic reader now marks Chords unavailable and continues to the 179 sequence requests. It refuses to commit the resulting incomplete image as a valid backup. Sequence continuation, complete backup alternatives, repeatability, wrong-ID, and disconnect retests remain pending.
- Sequence continuation reached `20 00 00`, but both bounded 242-byte RQ1 attempts also received no response. The trace is `data/DR5-transfer-trace 2.txt` (local diagnostic artifact). Kits and setup therefore support direct RQ1 under the tested conditions, while the captured chord and sequence bulk regions require a different initiation workflow or request mapping.

### 2026-08-10 - Passive panel dumps

- FULL passed: `data/DR5-panel-full-20260810-231629.syx`, 51,892 file bytes, 312 checksum-valid DT1 messages, and 48,772 payload bytes. SHA-256: `b33ddae0699740004ac4a1f48d45454462a6cb85321acb5669f7a480f2c41ec4`.
- SEQUENCE passed: `data/DR5-panel-sequence-20260810-231749.syx`, 44,982 file bytes, 179 messages, and 43,192 payload bytes. SHA-256: `307c89509fa646e3ae1cf3eaf3b1992ef40db37618c349a1e449cdf88d3448f8`.
- SETUP passed: `data/DR5-panel-setup-20260810-231832.syx`, 34 file bytes, one message, and 24 payload bytes. SHA-256: `c307a66f881fa8aa288b3d8f1262fd136f698c47e50ba6725d701206b39e4927`.
- Standalone SEQUENCE is byte-identical to the sequence suffix of the new FULL capture. Standalone SETUP is byte-identical to the setup message in FULL.
- Compared with the earlier MIDI-OX `backup1.syx`, the new FULL capture has the same framing, message map, device ID, kits, setup, and all sequence bytes. Only chord address `30 00 31` differs: old value `0x00`, current value `0x01`. This is consistent with one changed device-state byte, not a transfer-integrity failure.
- No MIDI was sent by any passive receiver. Each file was written to a temporary path, reopened, byte-verified, and atomically committed.
- Still pending after the break: repeat unchanged FULL captures, wrong-ID passive filtering, mid-dump disconnect/stall behavior, and export/validation of `.dr5x` from a received FULL image.

### 2026-08-12 - Dr5Doc request traces

- Separate Chords and Songs & Patterns traces show Dr5Doc first reading one readiness byte at `10 00 0F`.
- Dr5Doc requests the entire sequence region with RQ1 address `20 00 00`, size `01 00 00`; the DR-5 returns 179 DT1 messages and 43,192 payload bytes. Those messages are byte-identical to the passive SEQUENCE capture.
- Dr5Doc requests the entire chord region with RQ1 address `30 00 00`, size `01 00 00`; the DR-5 returns four DT1 messages and 852 payload bytes.
- The full trace establishes a 133-request order: readiness, 128 kits, sequence trigger, readiness, chord trigger, and setup.
- Dr5Doc settings were 32 SysEx buffers, 4,096 bytes per buffer, and a 2,000 ms timeout. The current app's complete-backup inactivity timeout is also 2,000 ms with one retry. Its MIDI callback immediately copies messages to an application queue, which is drained every 20 ms.
- The Dr5Doc sequence transfer ran for approximately 25.3 seconds; the complete read ran for approximately 36.0 seconds. Receive-buffer capacity is not a useful speed control because the device's observed message pacing dominates.
- First reproduced-workflow hardware run: the bulk trigger succeeded and sequence data streamed to 92%, proving the recovered request. One 242-byte message was absent: address `22 37 7A` was followed by `22 3B 5E`, skipping expected address `22 39 6C`. The app failed safely, committed no backup, and exported `data/DR5-transfer-trace-20260812-230105.txt` as a local diagnostic artifact.
- JUCE 8.0.4's Windows backend has 32 native SysEx headers of 256 bytes, compared with Dr5Doc's configured 32 of 4,096 bytes. Each maximum-size DR-5 message is 252 bytes including framing and therefore fits, but the relationship between the small margin and the single dropped message is not yet proven.
- A subsequent run lost different 242-byte messages on its two attempts: `22 03 02` initially and `20 0D 1E` on retry. This rules out one consistently unreadable address. Both streams otherwise ran to the normal sequence end.
- Two following reads completed and produced valid archives with identical embedded SysEx SHA-256 `b33ddae0699740004ac4a1f48d45454462a6cb85321acb5669f7a480f2c41ec4`. This also exactly matches the validated passive FULL capture. The archives are `data/DR5-backup-20260812-232056.dr5x` and `data/DR5-backup-20260812-232339.dr5x` (local hardware artifacts).
- In the exported successful trace, a gap was reported at +9.838 seconds, the first sequence stream reached its expected final message at +31.343 seconds, and retry occurred at +33.356 seconds. Most of the visible wait was the DR-5 safely finishing its current stream; 2.013 seconds was the inactivity timeout after the known end.
- The read session retains checksum-valid blocks by address across attempts and rejects any conflicting overlap. It now retries immediately when an incomplete bulk stream reaches its known final DT1 boundary; the inactivity timeout remains a fallback when the final message is lost. Completion requires complete byte coverage and the current stream's safe end boundary. Deterministic tests drop different sequence messages on the initial and retry streams and verify exact reconstruction without a timeout wait.
- Wrong displayed SysEx ID passed: the connection test reported an accurate timeout and created no backup.
- Briefly interrupting one MIDI cable during a kit read produced a retry and a valid complete archive, `data/DR5-backup-20260812-233754.dr5x`. Its correlated local trace is `data/DR5-transfer-trace-20260812-233907.txt`.
- Briefly interrupting the other MIDI cable during a kit read also produced a retry and a valid complete archive, `data/DR5-backup-20260812-234123.dr5x`. Its correlated local trace is `data/DR5-transfer-trace-20260812-234244.txt`.
- Both interruption-recovery archives contain 51,892 SysEx bytes with SHA-256 `b33ddae0699740004ac4a1f48d45454462a6cb85321acb5669f7a480f2c41ec4`, exactly matching the two earlier host backups and passive FULL capture.
- Leaving a MIDI cable disconnected beyond the timeout produced the expected safe failure. Brief interruption recovery, sustained interruption failure, and retry-boundary status behavior therefore pass.
