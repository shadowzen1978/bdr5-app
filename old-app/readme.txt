Dr5Doc Version 1.49b
--------------------

This program will allow you to send and retrieve data to and from a
BOSS DR-5 connected via a suitable MIDI interface and cable.

Not all the functions in the design are implemented at this point in
time.  Some buttons are disabled (greyed out) but it is hoped that
these features may appear in a future version.

New in this release
-------------------

1.49b 13/09/99 Fixed a problem with uploading chord data corruption.
               Fixed the problem with not remembering the selected MIDI
               out device between sessions.

1.49 24/02/99 Added trace facility to help locate comms problems.

1.48 17/01/99 Added message timeout value for slower MIDI ports.
              Corrected hints on Compete System transfer section.

1.47 14/12/98 Fix for the upload of complete system data.
              Added Pattern viewing.

              Preset Kits are now loaded from the file PRESKITS.PTK.
              This allows patterns using them to be commented
              correctly.  Preset kits can now be viewed and printed
              from the kits page.

1.46 Fixes the broken Kit saving.  Allows complete systems to be loaded.

1.45 This is an interim release which allows access to the Pattern
     Headers but not the Pattern bodies.
     Adds Preset Kit and Pattern names.
     Removed Log page as this caused memory problems on some PCs.

1.4  Added Song List view, edit and print.

1.32 Limited Log File size to avoid running out of memory on 16 bit
     machines.
     Added Complete download for all DR-5 sections.

1.31 Name change as the Web contains several other 'things' called DrDoc
     Removed some experimental code which caused a few people to have
     errors when downloading Songs & Patterns.

1.3  Fixed problem with MIDI Thru generating extra data which confused
     the program during long downloads.
     Added Chord stuff.
     Added status messages for each transfer page section.
     Added Save, Clear and search for errors on Log page.
     Added Print Setup.
     Fixed check digit problem from DR-5 manual error.

1.2  fixed some problems with failed connections creating 'phantom'
     errors.
     Added SysEx Device ID to transfer page.
     Added saving MIDI devices and SysEx device ID to DRDOC.INI.
     Added ability to edit kit data.

1.1  Added ability to edit setup data.
     Added SysEx log page.

1.0  Original release.

Installation
------------

Simply copy the all the files to a directory/folder of your choice.


Running the program
-------------------

Before running the program make sure that your DR5 is
connected to a MIDI port and that it is switched on but
not playing a Song, Pattern or Demo.  In & Out connections
are both required.  Connect the Out on your PC to the In on
the DR-5 and the In on the PC to the Out on the DR-5.

To run the program, first make sure that the correct In
and Out MIDI devices are visible in the MIDI Setup panel on
the Transfer page.  If they are not then select the correct
ones from the pull down list.  Some older sound cards
require a jumper or switch setting before an external device
can be connected.  The object here is to have the software
"talk" to the outside world.  If you've not interfaced a MIDI
device with your PC before you may have the Multimedia
settings set to the internal synth found on most sound cards.
Check your documentation.

Pressing any of the pads on the DR5 will send MIDI messages
to the PC.  These are not displayed but do register in the
MIDI Event Count at the bottom right. This proves that the
DR-5 is 'talking' to the PC.

Ensure that the SysEx device ID setting on your DR-5 is not
set to OFF and that the value is the same as the SysEx Dev
ID field on the Transfer page.

Click on the Test button to check that the PC and DR-5 are
communicating correctly.

If all this fails then check that the sound card is installed
correctly and that the drivers are the most recent.  Under
Windows 95, click on Start, Settings, Control Panel.  Then
select Multimedia, click on the MIDI tab, ensure that there
is a MIDI device visible with the capability of connecting
to an external device.  If not your MIDI interface (sound card)
may need new driver software or be replaced with one that has
external device capability.

Transfer
--------

This page is used to get data from the DR-5 into memory, send
data from memory to the DR-5, save memory data to a disk file
and load a previously saved disk file to memory.

The page is split into six sections.

Once a section has been downloaded (or loaded from a disk file)
it can be uploaded to the DR-5 (or saved to a disk file).

COMPLETE SYSTEM
===============

This section allows all the user definable parts of the DR-5
memory to be downloaded and save to disk.  This is a 'snapshot'
of all the settings you can alter on your DR-5.  This is useful
for doing a complete backup prior to doing any (potentially
destructive) experimentation.  It can also be useful if you ever
need to send your DR-5 away for repair as Roland warn that the
unit may be returned with all the memory erased.

Complete backup files can be uploaded thus restoring your machine
to the state it was in when you did the original download.

KIT DATA
========

This section lists the user definable and preset kits installed
and the pad assignments and settings.  Click the download button
to get the data from the DR-5, then click the Kits tab to view
the settings.

Clicking on a kit in the left-hand column will display the pad
assignments in the centre panel.  Clicking on a pad will display
the settings for that instrument in the right-hand panel.  The
three pads on the bottom line of the centre panel represent the
instrument tracks 1-3.

Clicking the Preset Kits button will display kits P00 to P47.
The settings for these kits cannot be edited.

SONGS & PATTERNS
================

This section lists the Songs and Patterns.    Click the download
button to get the data from the DR-5, then click the Songs or
Patterns tabs to view the settings.

This data can be saved to disk in a named file and retrieved
later by clicking the floppy disk button and the open folder
button respectively.

Once a data set is loaded (either by downloading from the DR-5 or
reading a disk file) it can be uploaded back into the DR-5 using
the Upload button.  Please note that this completely overwrites
any songs and patterns which are currently installed on the DR-5.
Kits assigned to patterns are not transferred, the patterns will
become associated with the current kits installed in the DR-5.
You may need to transfer the Kit data separately (see below).

To edit a song select the Song page tab then click on its name
in the left-hand list box.  The song steps will be displayed in
the centre list box.  The song and current step parameters are
visible for editing in the right hand panel.  Click in the fields
in this panel to modify a value.

Use the Append button to add a new step to the end of the list.
Use the Insert button to insert a new step at the current
position in the list.  Use the Replace button to overwrite the
current step.  The Delete button will delete the current
selection.  The Print button will print the complete song (up to
99 steps) in a tabular format.

To edit a pattern select the Pattern page tab and then click on
its name in the left-hand side list box.  Pattern header details
will appear in the panel on the right.  Modify these values as
desired, click the Update button to save the details back into
the pattern buffer.  Please note that some settings of time
signature may cause the DR-5 to truncate the stored pattern.
Refer to the DR-5 Owner's Manual for more details.

Double clicking a pattern line will display a matrix view of the
pattern events for each track.  This view is read only and
cannot be changed.

CHORD DATA
==========

This section allows all Original Chord data and Chord Assign
data to be downloaded for saving to a disk file or for loading
from a disk file to be uploaded to the DR-5.

This information is read-only.


SETUP PARAMETERS
================

This section lists all the parameters for setting up the DR-5 such
as tuning, MIDI channel assignments, track volumes etc.  Click
Download to get the data from the DR-5, then click the Setup tab
to view the settings.

WARNING: Changing some settings may prevent Dr5Doc from continuing
with the session.  These settings may have to be manually changed
via the front panel of the Dr-5 before communication with the DR-5
can be restored.

Notes
-----
When viewing Kits:

Click on the SUMMARY button to print a table of the currently
highlighted kit details.

Click PAD LAYOUTS to print a table of Pad and Track assigments.

To save paper I've tried to 'intelligently' scale the
this last report into a grid.  Depending upon your
printer (and your eyesight) you can choose various
arrangements for the report.  2x2 is OK, 4x4 needs good
eyes.  Note: 1x1 only prints the current kit but scales
it to fill the page.

Pattern data.
So far the Pattern page only allows you to view and modify
pattern header information.  You can view but not modify the
events which make up a pattern. (Yet!)

Chord data can only be downloaded from and uploaded to
the DR-5.  This data cannot be viewed or edited but can
be saved to and read from disk files.

Limitations and Restrictions
----------------------------
This program is designed to work with the Boss Dr.Rhythm
Section DR-5.

Currently the program can handle the user definable
kits U00-U15, Preset Kits P00-P47, user definable songs and
patterns, Setup information and Chord data.

Some settings for the Pad Layout report may produce a
printout which is difficult to read on some printers.

The frequency of the Master Tuning parameter displayed on
the Setup page is only an approximation of the value shown
on the DR-5 display, based on 40 cents=1Hz.

This program is Freeware.  It may not be sold under any
circumstances.

Thanks to David Churcher for his MidiIn and MidiOut Delphi
components used in this program to handle the SysEx transfers.

Thanks also to Chris Dewhurst for his help in providing
information about the song and pattern data lengths.

I cannot be held responsible for the program not working
or any problems which may occur after its installation
or use.  If you do have problems contact me with a
description and I'll do my best to help sort it out.

Any comments or suggestions to improve the program are
very welcome.

February, 1999

Copyright (c) 1998-9, Paul McManus
paul@rubicsys.demon.co.uk

For general support and chat regarding the DR-5 please visit
http://clubs.yahoo.com/clubs/rolandbossdr5supportgroup
