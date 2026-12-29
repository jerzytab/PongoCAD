# ADR 0107: Editing dimensions

## Status

Accepted

## Context

The Dimension menu still had ten greyed out entries, all for changing dimensions already drawn.

## Decision

- `DIMSPACE`, `DIMBREAK`, `DIMOBLIQUE`, `DIMTEXTHOME`, `DIMTEXTANGLE`, `DIMTEXTLEFT`, `DIMTEXTCENTER`, `DIMTEXTRIGHT`,
  `DIMUPDATE` and `DIMREASSOCIATE` work. Nothing in the menu is greyed out.
- `Dimension` has three new fields.
  - `slant`, of the extension lines from the dimension line. It turns with the dimension, and the value stays the distance
    across, as in AutoCAD.
  - `textAngle`, in the drawing.
  - `breaks`, pairs of points. A part of a line between such points is not drawn. A break on none of the lines does
    nothing, so moving the dimension line needs no special care.
- Texts at the ends are ordinary shifts of the text, worked out once. They do not depend on a setting of the style.
- `DIMREASSOCIATE` only changes the points. The links are found by them, as for a new dimension.
- In DXF a slant is group 52, which libdxfrw writes in a place AutoCAD refuses, so it is added after writing, and a turned
  text is group 53. Breaks are AutoCAD's `BREAKDATA` objects (`DxfDimensionBreaks`), at fixed points.
- Schema 57 of .pongo files adds the three fields, only when one is used.

## Consequences

- Breaks do not follow the objects that cross. `DIMBREAK` has to be run again after those move.
- AutoCAD draws slanted lines from our files as they are, but makes them perpendicular when it changes the dimension. It
  does the same with its own dimensions read from DXF.
