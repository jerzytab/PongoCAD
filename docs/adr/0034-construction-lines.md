# ADR 0034: Construction lines (XLINE and RAY)

- Status: accepted
- Date: 2026-12-22

## Context

XLINE and RAY were in the menu without an effect, and disappeared from DXF files. Such lines have no
end, while the rest of the program assumes that every object fits in a finite rectangle: finding objects,
snapping, Zoom Extents, plotting, hatching and drawing on the screen.

## Decision

1. One type `geometry::ConstructionLine`: a base point, a direction of length 1 and the mark of a ray. A
   zero direction cannot be made (`through` refuses it, and so do the file readers).
2. Two separate rectangles. `boundingBox()` is empty, so the lines affect neither Zoom Extents nor the
   plotted area, as in AutoCAD. `searchBounds()` is infinite and serves for searching. A block with such a
   line has the mark `endless` and is also searched for everywhere.
3. For intersections the line is cut to a segment near the other object (`near`), so the result does not
   depend on how far the base point lies. For drawing it is cut to the view (`within`), and the pattern of a
   dashed line is counted from the base point, so it does not float when the view is panned.
4. TRIM and BREAK leave rays or segments. EXTEND lengthens a ray backwards, and for an xline gives the reason
   of the refusal. FILLET and CHAMFER compute the corner on a long enough segment and give back a ray.
5. Hatches accept construction lines as a boundary. REGION skips them, because alone they do not make a
   closed outline.
6. `.pongo`: the types `xline` and `ray`, schema 17, written only when the drawing contains them. DXF: real
   `XLINE` and `RAY`.
7. The Polish name of RAY is PÓŁPROSTA as in the Polish AutoCAD. PROMIEŃ stays as an alias.

## Consequences

- An older version of PongoCAD cannot open a drawing with a construction line.
- A line in DXF that runs along the Z axis has no direction in the plane; it is skipped and listed in the
  import report.
- A selection window never contains the whole line; a crossing window or a click selects it.
