# ADR 0155: Saving an opened DWG in its own file

## Status

Accepted. Replaces the points of [ADR 0147](0147-opening-dwg-files.md) and [ADR 0148](0148-saving-copies-as-dwg.md) that an opened
DWG is not tied to its file and is never written over.

## Context

Saving a drawing opened from a DWG asked for a new name each time it was opened. For people who exchange DWG files all day this was
the most annoying part of the program. The reason for it stays: what we write is in the format of AutoCAD 2004 and may hold less than
the file that was read.

## Decision

- An opened DWG is tied to its file. `QSAVE` writes to it without asking, and `SAVEAS` offers DWG beside .pongo and DXF.
- Before a DWG that PongoCAD has not written is replaced, it is copied beside itself as “name - original.dwg”. When there is
  another file of that name, a number is added; the same contents are not kept twice. If the copy cannot be made, nothing is saved.
- PongoCAD knows its own files by their SHA-256, the last 200 of which are in the settings. So a file changed meanwhile in another
  program is kept again, and one that only PongoCAD writes is not.
- The checks of ADR 0148 stay: the file is read back before it replaces the old one, and the user is told what it lacks. The same list
  is shown in a window once, later only in the console.
- The warning at opening says this instead of asking for another format. Files written by PongoCAD open without it.
- Objects of kinds that the reader does not know, such as solids, are counted as left out. Before, nothing was said of them.

## Consequences

- Every saving converts the drawing twice, so it takes longer than that of a .pongo file.
- Dynamic blocks become plain and constraints are lost once the file is opened again. The console says so at every saving.
- On another computer, or with the settings removed, a file written by PongoCAD is kept as an original once more.
- A DXF with objects that were left out still asks for a new name.
- Scripts and writing a block to a file still do not write DWG.
