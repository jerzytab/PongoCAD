# ADR 0062: External references

- Status: accepted
- Date: 2026-12-22

## Context

A design is usually drawn over an underlay, for example a base map from another file. Pasting the map makes the drawing bigger, mixes the layers and does not show later
changes of the map.

## Decision

1. **An underlay is a block with the path of a file** (`BlockTraits::file`). Drawing, snapping, scale, rotation, layouts and plotting work without separate code.
2. **The `.pongo` file has only the path**, full and relative (schema 30). We first look for the file next to the drawing, so a design can be moved together with its
   underlays.
3. **Layers of an underlay** are in the table as "mapa|DROGI" (file|layer). They can be turned off and recoloured, and the settings stay after a reload. They cannot be
   current, renamed or deleted.
4. **Styles and blocks of an underlay** stay inside it and do not mix with those of the drawing.
5. **An underlay goes to the bottom**, by default on the locked layer "Podkład" (Polish for underlay; the name is the same in both languages). It cannot be selected or moved
   then, but snapping works. No command changes its contents.
6. **A missing file:** a message when opening, a label in the drawing and a status in the EXTERNALREFERENCES window. Saving does not lose the link. A failed reload leaves what
   was loaded.
7. **An underlay in an underlay** is loaded too. A circle of files is broken and reported.
8. **DXF** gets the underlay for good, as a block with layers "mapa$0$DROGI", as with binding in AutoCAD.
9. **Large blocks** (from 500 objects) have a spatial index, so that the cursor and zooming do not go through the whole map every time.

## Consequences

- Changes of the file are seen after the drawing is opened again or after Reload, not at once.
- A new colour of a layer in the underlay file does not change a colour already set in the drawing.
- Opening a drawing reads files from the paths saved in it, also from the network.
- Clipping, and references in DXF files from AutoCAD, are described in [ADR 0063](0063-clipped-references.md).
