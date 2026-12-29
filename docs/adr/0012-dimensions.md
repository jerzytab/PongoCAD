# ADR 0012: Dimensions

## Status
Accepted — stage 7, part three (7c).

## Context
A dimension is several lines, arrowheads and a text, but on the drawing it should be one
object that computes its value and can be rearranged. AutoCAD writes to DXF both
the points and a ready picture in a `*D` block.

## Decision
1. **One type `Dimension`** at the end of `EntityGeometry`, with a kind: linear, aligned,
   radius, diameter, angle. It remembers only the measured points, the position of the
   line and a text typed by hand. Lines, arrowheads and the text are computed by
   `parts()`, used by drawing, picking, exploding and export.
2. **The text moves along the dimension line** (`textShift`, counted from the middle towards
   the second point), so rotating, mirroring and moving the line do not lose it.
3. **The style is a table in `Document`**, and a dimension has a copy of it. So the geometry
   does not need the document. `Document` keeps the copies equal to the table: when an
   object is added and when styles change. One command changes them,
   `SetDimensionStylesCommand`. The default style is ISO-25 of `acadiso.dwt`.
4. **Layout as in ISO-25**: the text above the line and along it, read from the bottom or
   from the left. When space is short, first the arrowheads go outside, then the text.
5. **An angle** is stored as a vertex and two points; the position of the arc says which side
   to measure. `betweenLines()` reduces a dimension from two lines to this.
6. `.pongo` has `schema_version` 4 (`dimension_styles`, the object `dimension`).
   Older files get the ISO-25 style.
7. **DXF**: we write DIMENSION together with a `*D` block. In the finished file the adapter
   adds the subclass name of a three-point dimension and removes from DIMSTYLE the
   groups 340/341, where libdxfrw writes names instead of handles.

## Consequences
- A dimension is not associated with an object: changing the object alone does not fix it,
  one has to move a grip or select both for editing.
- An import loses: a text moved aside from the line, oblique extension lines, tolerances
  and changes of style made for one dimension. Ordinate dimensions are skipped and counted
  in the report.
- Arrowheads are an arrow or an oblique tick; other arrowhead blocks become an arrow.
- The text of a dimension, like any text, has a text style (ADR 0015).
