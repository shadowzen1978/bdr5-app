# Boss DR-5 Management App

In ./old-app directory is an old Windows program, originally developed to run under Windows 98 to backup and restore data to a Boss DR-5 drum machine using SySex.  It no longer runs under modern versions of Windows, I have to run it under a VM of Windows XP, which is also obsolete and under that system it has issues running stable.

The intent in this repo is to create a modern application that can run, preferably cross-platform, to reliably and consistently download and restore data to this device.  The data will be midi and sysex data and the application should safely handle this by downloading a backup of current machine data before uploading data.  We should also have an offline preview of the data contents to see what is present.

I am pasting screenshots of the old-app running under the VM to get a sense of it's capabilities beyond it's readme.txt documenation.  Because we cannot run under Windows 10 or 11, we will not be able to set up a UI harness to get more information out of the original app other than the screenshots (unless we can do something eqivalent to running it in a VM but without the overhead).

In the hardware info dir is a hi-res picture of the device and its associated manuals.  These are image scans in a pdf document so will need to be OCRed for content.

Due to age and quality of the manuals, I intend to put much of this content into the new app for reference, in the form of an html manual.

## Development status

Phases 1 and 2 are complete. The Windows read-only backup MVP has passed its Roland UM-ONE hardware acceptance tests. See `PLAN.md` for the roadmap and `AGENTS.md` for repository working rules.

The current application discovers MIDI ports, tests a DR-5 connection, receives panel-initiated FULL/SEQUENCE/SETUP dumps without sending MIDI, performs a complete host-initiated RQ1 read using the workflow recovered from Dr5Doc traces, safely combines checksum-valid retry data after intermittent receive loss, saves validated captures atomically, imports/exports `.dr5x`, `.syx`, and `.dr5`, shows a read-only summary, and exports a transfer trace. Passive and host-initiated workflows have passed Windows 10/Roland UM-ONE hardware tests. It contains no DR-5 write workflow and sends no DT1 data.

## Building

Requirements:

- CMake 3.22 or newer
- A C++20 compiler
- Ninja or another CMake-supported build tool
- Windows 10/11 for the initial supported build

Run these commands from a Visual Studio Developer PowerShell or Developer Command Prompt:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

The JUCE 8 desktop application is configured separately because the protocol tests do not need GUI or audio dependencies:

```powershell
cmake --preset windows-juce-debug
cmake --build --preset windows-juce-debug
```

Launch `build/windows-juce-debug/bdr5_app_artefacts/Debug/BDR5 Manager.exe`.

For hardware testing, stop playback on the DR-5, connect both Roland UM-ONE MIDI ports, select the displayed SysEx ID (10 for the reference fixture), and use **Test connection**. For a reliable bulk capture, arm **Receive device dump** with `FULL`, then start a matching `FULL` dump from the DR-5 panel. The receiver is passive and sends no MIDI. See `docs/hardware/phase2-read-test.md` for the controlled procedure.

## Headless inspection

```powershell
build/windows-debug/bdr5_cli.exe validate sysex_dumps/backup1.syx
build/windows-debug/bdr5_cli.exe inspect sysex_dumps/backup1.syx
build/windows-debug/bdr5_cli.exe inspect data/backup1.dr5
```

The CLI also accepts versioned `.dr5x` archives.

File dialogs remember the last folder selected across application launches. Transfer traces use timestamped filenames, record UTC start/export metadata, and show event times relative to the start of the transfer.

The build directory is ignored and source fixtures are never modified.
