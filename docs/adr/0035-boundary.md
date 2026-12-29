# ADR 0035: BOUNDARY, and the plot style of layers in DXF

- Status: accepted
- Date: 2026-12-22

## Context

BOUNDARY was in the menu without an effect, although HATCH can already find the area around a point. The
check (AUDIT) in AutoCAD also reported that every layer in our DXF files lacks a plot style.

## Decision

1. BOUNDARY uses `HatchBoundary`. The preview computes curves with the accuracy of drawing, a click with the
   accuracy `Fine`, because the result is sometimes measured. Texts are not islands here, unlike in hatches.
2. The result is a polyline for every outline or one region with holes. Islands can be turned off. Both
   settings are remembered until the program is closed.
3. An outline that lies on an ellipse or a spline differs from it by less than can be measured, but the arcs
   then crossed many times and the next area did not close. In `PlanarGraph` sides that run together are now
   cut only at their ends, not at apparent intersections.
4. libdxfrw gives layers the plot style `F` but does not write the style itself. We add the dictionary
   `ACAD_PLOTSTYLENAME` with the style `Normal`, as AutoCAD does.

## Consequences

- The fix of intersections also works for hatches, regions and offsets.
- The outline is not associated with the objects it was made of, as in AutoCAD.
- The console version of AutoCAD has no BOUNDARY command, so the result was not compared with it directly.
