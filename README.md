# Boss DR-5 Management App

In ./old-app directory is an old Windows program, originally developed to run under Windows 98 to backup and restore data to a Boss DR-5 drum machine using SySex.  It no longer runs under modern versions of Windows, I have to run it under a VM of Windows XP, which is also obsolete and under that system it has issues running stable.

The intent in this repo is to create a modern application that can run, preferably cross-platform, to reliably and consistently download and restore data to this device.  The data will be midi and sysex data and the application should safely handle this by downloading a backup of current machine data before uploading data.  We should also have an offline preview of the data contents to see what is present.

I am pasting screenshots of the old-app running under the VM to get a sense of it's capabilities beyond it's readme.txt documenation.  Because we cannot run under Windows 10 or 11, we will not be able to set up a UI harness to get more information out of the original app other than the screenshots (unless we can do something eqivalent to running it in a VM but without the overhead).

In the hardware info dir is a hi-res picture of the device and its associated manuals.  These are image scans in a pdf document so will need to be OCRed for content.

Due to age and quality of the manuals, I intend to put much of this content into the new app for reference, in the form of an html manual.
