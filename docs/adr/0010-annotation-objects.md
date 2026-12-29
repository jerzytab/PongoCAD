# ADR 0010: Point, ellipse and text

## Status
Accepted — stage 7, part one (7a).

## Context
A technical drawing needs labels, and `core` does not know Qt, so it cannot ask about
fonts. Yet without the width of a text neither selection, zoom nor alignment works.

## Decision
1. New types in `EntityGeometry` (at the end of the variant): `Point`, `Ellipse`, `Text`.
2. **Ellipse** as in DXF: centre, vector of the major axis, ratio of the axes (0, 1],
   start and end parameters; equal parameters = a full ellipse. When the other axis is
   longer, `normalized()` swaps the axes.
3. **Text**: one type for TEXT and MTEXT, lines are separated by `\n`. The height is
   the height of a capital letter. The widths of Arial characters are a table in `core`;
   the canvas fits the outline of the font to them, so a missing Arial does not change
   the drawing. A text is selected anywhere in its frame. MIRROR leaves it readable
   (like MIRRTEXT = 0).
4. **Typing**: a tool reports `wantsText()` and the canvas gives it all printable keys
   (also AltGr). The command line passes coordinates, options and text to the running
   command before it takes them for the name of a command.
5. **DXF**: one line → TEXT, many → MTEXT. On import the formatting of MTEXT is removed
   and the text is wrapped to the width of the column. The "Embedded Object" of
   AutoCAD 2018+ is cut out, because libdxfrw would overwrite the position with it.
6. The `.pongo` format has `schema_version` 2. Version 1 still opens.
7. OSNAP: "Node" and "Insertion". A centre caught through the circumference now gives
   way to quadrants, intersections and ends on that circumference.

## Consequences
- An ellipse can be an edge for TRIM/EXTEND, but is not cut itself. OFFSET does not
  support it: a curve parallel to an ellipse is not an ellipse.
- Intersections of an ellipse with arcs are found numerically; tangency alone is not
  reported.
- Next in stage 7: text styles, linetypes and lineweights, spline, dimensions, hatches.
