# ADR 0025: Splines and ellipses in editing commands

## Status
Accepted. Adds to [ADR 0008](0008-edit-geometry.md) and [ADR 0014](0014-splines.md).

## Decision
1. **OFFSET** of a spline and an ellipse gives a spline (`Spline::offset`), because an offset
   ellipse is not an ellipse. Loops are cut out, so the result may be several curves.
2. **TRIM and BREAK** leave an elliptical arc of an ellipse.
3. **EXTEND** leads a spline further straight, along the tangent. An elliptical arc grows along the
   ellipse.
4. **JOIN** with a curve in the chain gives one spline of the same shape. Arcs of one ellipse stay an
   elliptical arc.
5. **FILLET** finds the tangent circle numerically. Closed curves stay whole.

## Consequences
- An offset is an approximation with a small, controlled error and has more control vertices than
  the original.
- CHAMFER works for lines, arcs and polylines ([ADR 0029](0029-revision-cloud-and-arc-chamfer.md)).
