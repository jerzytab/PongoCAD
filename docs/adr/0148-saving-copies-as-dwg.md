# ADR 0148: Saving copies as DWG

## Status

Accepted. Replaces the point of [ADR 0147](0147-opening-dwg-files.md) that DWG files are not written.
Partly replaced by [ADR 0155](0155-saving-an-opened-dwg.md): an opened DWG is saved in its own file.

## Context

Many recipients ask for DWG and cannot, or do not want to, convert a DXF file. Using an installed AutoCAD or the closed libraries
of the Open Design Alliance would tie an open program to closed ones. LibreDWG writes DWG too, but AutoCAD opened none of the files
it made of our DXF files as they were.

## Decision

- `EXPORTDWG` saves a copy. The drawing stays with its own file, and `SAVE` still refuses DWG. A DWG that was opened in this window or
  attached to the drawing is never written over, as the copy may hold less than it does.
- The program `pongocad-dwg` converts both ways. It is a short `main` of ours on the sources of LibreDWG, instead of its `dwg2dxf`
  and `dxf2dwg`, which would carry the same library twice.
- The format is that of AutoCAD 2004: AutoCAD refuses what LibreDWG writes in later ones, and the one of 2000 has no true colours.
- Before the conversion the drawing gets plain blocks in place of dynamic ones, as they look now, and no constraints (`withPlainBlocks`).
  Then `withDetailsForDwg` adds to the DXF what LibreDWG needs to be told: owners of objects, handles of tables, nameless blocks. Only
  this copy of the DXF is changed.
- The copy is made in a temporary folder and read back. Objects of every kind and layers are counted against the DXF it was made
  of, and the user is told of any difference. A file that cannot be read back is not saved.

## Consequences

- Checked by hand on 97 sample drawings: AutoCAD 2027 opens all the copies. Apart from the blocks that were dynamic, they hold the same
  objects as our DXF files of these drawings.
- The check counts objects; it does not compare how they look.
- `AUDIT` in AutoCAD reports, and repairs, the end of the list of attributes in blocks that have them, and numbers in names of some
  nameless blocks. No object is lost by that.
- The program takes about 12 MB more on the disk.
- After an update of LibreDWG the check in AutoCAD has to be done again.
