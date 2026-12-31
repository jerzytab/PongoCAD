# ADR 0147: Opening DWG files

## Status

Accepted. Partly replaced by [ADR 0148](0148-saving-copies-as-dwg.md): copies can be saved as DWG, and the program is now `pongocad-dwg`.
Partly replaced by [ADR 0155](0155-saving-an-opened-dwg.md): an opened DWG is saved in its own file.

## Context

Most drawings in the world are DWG files, a closed format of Autodesk. Until now they had to be saved as DXF in another program.
libdxfrw, which reads our DXF files, was tried on 97 sample drawings of AutoCAD: it read 46, refused the format of 2018, crashed or
hung on four, and leaves out attributes, tables and multileaders. LibreDWG (GPL-3.0-or-later) read all 97, and what PongoCAD shows
of them is nearly the same as from the DXF files that AutoCAD writes of the same drawings.

## Decision

- PongoCAD runs `dwg2dxf` of LibreDWG in a process of its own, in a temporary folder, and reads the DXF file it makes with its own
  reader. A damaged file can stop only that process. After two minutes it is stopped.
- We build `dwg2dxf` ourselves from the released sources of a pinned version, with a checksum. Writing DWG, JSON and binary DXF
  and the objects of programs built on AutoCAD (Civil 3D, Architecture, Mechanical) are left out: four fifths of the code.
- Only the `dwg2dxf` that comes with PongoCAD is used, never another one found in the system.
- What LibreDWG writes otherwise than AutoCAD is completed in `DxfFromDwg.cpp`: old names of attached drawings, hidden
  dimensions of constraints and rotations in dynamic blocks.
- DWG files are not written. AutoCAD opens our DXF files, and a badly written DWG could ruin the only copy of a drawing. So an
  opened DWG is not tied to its file: saving asks for a new name.
- Opening a DWG shows a warning that parts of it may differ or be missing. The user can switch it off, but it always comes when
  something was left out.
- An attached DWG is read itself. A DXF saved under the same name stands for it only when the DWG is missing.

## Consequences

- The program takes about 20 MB more on the disk and the installer about 4 MB more. A clean build takes a few minutes longer.
- Objects of Civil 3D and the like are left out.
- LibreDWG does not write the networks of constraints in full. Constraints of a drawing are lost, and dynamic blocks with
  constraints open as plain blocks, in the look they were saved with.
- A long conversion holds the window, as opening any large drawing does.
- The source package carries the sources of LibreDWG, as its license asks.
- Programs for fuzzing do not cover LibreDWG: it is another project, and it works apart from PongoCAD.
