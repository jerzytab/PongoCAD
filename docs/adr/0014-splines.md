# ADR 0014: Splines

## Status
Accepted — stage 7, part five (7e).

## Context
A spline is needed for break lines and free profiles. DXF files have arbitrary NURBS
curves, which must be shown and given back without a change of shape.

## Decision
1. **`Spline` is a NURBS curve as in DXF**: degree, control vertices, knots and optional
   weights. Fit points are an extra: when present, they are the grips, and after one is
   moved the curve is computed again.
2. **Through points** goes a cubic curve of continuous curvature, with free ends or closed
   without a kink; knots follow the chord lengths.
3. **A piece of a curve (`part()`) is exact**: it is made by inserting knots. So TRIM and
   BREAK give splines, not polylines. A piece has control vertices, without fit points.
   Choosing what remains after a cut is shared by splines and other objects.
4. **Intersections** are found by a change of sign on samples and bisection, and for two
   splines by Newton's method.
5. **The boundary of a hatch** replaces a spline with a chain of arcs. Ends of other
   objects that lie on a spline or an ellipse become its vertices. Otherwise a line trimmed
   at a spline would not close the boundary.
6. `.pongo` has `schema_version` 6. Older files read without changes.
7. **DXF**: fit points are added by the adapter, because libdxfrw does not write them.
   On import they stay only if they give exactly the same curve. Splines in hatch
   boundaries are read by the adapter straight from the file.

## Consequences
- A spline cannot be extended, offset, joined or filleted.
- There are no end tangents, no fit tolerance and no SPLINEDIT command.
- A mere touch (tangency) without crossing is not detected as an intersection.
