xSysInfo @VERSION@ for FamiOS

xSysInfo shows what is inside a classic Amiga and how fast it is: software,
hardware, speed, memory, drives and expansion boards. This is the version
with a FamiOS window in place of the classic and MUI ones. It finds and
measures the same things with the same code.

Needs: a 68020 or better and AmigaOS 3.0 or newer.
identify.library is in Libs; a copy in LIBS: is used first.

Start it from its icon, or from a Shell:

  xSysInfo           opens the window
  xSysInfo BRIEF     writes a short report
  xSysInfo FULL      writes the whole report
  xSysInfo WHICH     writes a report in WhichAmiga's format
  SCSI               also checks the A3000's SCSI chip
  DEBUG              keeps a log in RAM:xSysInfo.log
  SCREEN=name        opens on that public screen (OWN, WORKBENCH or its name)

DEBUG and SCSI are also tool types of the icon.

Keys: 1-6 or Tab for the pages, left and right for the parts of a page,
Ctrl+R benchmarks, Ctrl+M measures the chosen memory or drive, Ctrl+T report,
Ctrl+W closes, Ctrl+Q quits.

A measurement stops the whole Amiga for some seconds. That is wanted: nothing
else may run meanwhile.

(C) 2025-2026 Stefan Reinauer, https://github.com/reinauer/xsysinfo
BSD 2-Clause License, see LICENSE.
