# ADR 0033: Offset of a polyline

## Status
Accepted.

## Context
OFFSET moved the chords of the sides of a polyline and left the old bulges. For straight sides this
worked as long as none disappeared. With arcs the shape came out wrong.

## Decision
1. **The reference is AutoCAD 2027.** The test `test_polyline_offset.cpp` contains 33 of its cases, also with
   tight arcs, narrowings and polylines that cross themselves.
2. **An arc stays an arc with the same centre** and a changed radius. When the radius falls to zero, the
   arc disappears.
3. **Neighbours meet**: they shorten or extend to the intersection. If they never cross, an arc with a radius
   equal to the distance goes around the corner.
4. **What does not lie too close stays.** We divide the result into pieces where it crosses (`PlanarGraph`,
   shared with regions and hatches). Pieces closer to the polyline than the given distance fall off, and so
   do those in the spike of an extended corner. So the result may have several parts or none.
5. **An independent check**: for straight sides the result must be the same as from `Region::offset()`.

## Consequences
- `offsetGeometry()` no longer handles polylines, `offsetObject()` does.
- The time grows with the square of the number of sides, so the preview is computed once for each side.
- There is no OFFSETGAPTYPE variable; we work as AutoCAD does with the value 0.
