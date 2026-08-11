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

1. Restore the correct ID and choose **Download & save backup**.
2. Select a new timestamped `.dr5x` path. Do not select an existing file.
3. Pass condition: all 131 requests complete, progress reaches 100%, and the saved archive reopens and validates.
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
