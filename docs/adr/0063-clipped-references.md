# ADR 0063: Clipping an underlay, and references in DXF

- Status: accepted
- Date: 2026-12-22

## Context

A map is sometimes much larger than the area of the design, and the rest of it disturbs on the screen and on the plot. The other matter is the exchange with AutoCAD, which
attaches only DWG files. It does not load a DXF file as a reference (checked in version 2027), and we do not read DWG.

## Decision

1. **The boundary belongs to the insert** (`Insert::clip`) and is stored in the coordinates of the block. So moving, rotating, scaling and mirroring need no separate code, and
   the same command clips ordinary blocks.
2. **XCLIP (XC)** takes the only underlay without asking. The boundary is a rectangle, a polygon or a drawn polyline, circle or ellipse. It can be turned off, turned on, deleted
   and drawn again, also on a locked layer.
3. **The hidden part does not exist for the cursor.** It can be neither selected nor snapped to. Drawing and plotting cut objects exactly at the boundary. Clips in a clipped
   block work together.
4. **The `.pongo` file** has schema 31, but only when something is clipped.
5. **DXF** stores the boundary as `SPATIAL_FILTER`, like AutoCAD, and reads it this way.
6. **A reference to a DWG** from a DXF file stays a reference. We read a `.dxf` or `.pongo` file of the same name from the same folder, and saving to DXF brings back the path to
   the DWG. Linetypes "mapa|OSIE" get the name "mapa$0$OSIE" when read, because without their reference AutoCAD would refuse the file.
7. **`.pongo` and `.dxf` underlays** go to DXF for good as blocks, because AutoCAD would not load them anyway.

## Consequences

- The boundary has only straight sides. Arcs are turned into short segments.
- An inverted clip (a hidden middle) cannot be drawn here, but one from AutoCAD is read, because in the file it is an ordinary polygon with a slit.
- EXPLODE on a clipped block gives its whole contents.
- A hatch near the boundary may take into account the hidden end of a cut line.
