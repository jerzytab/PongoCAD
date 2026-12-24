# ADR 0008: Geometry of editing (TRIM, EXTEND, FILLET, CHAMFER, BREAK, JOIN)

## Status
Accepted — stage 6.

## Context
Editing commands must work the same on lines, arcs, circles and polylines (also
with bulge arcs). Writing separate code for every pair "command × type of object"
would multiply cases and bugs.

## Decision
1. All geometry of editing is in `core_model` (`EditGeometry.hpp`), without Qt,
   as pure functions that return `std::expected<…, EditError>`. The error message
   goes straight to the command line.
2. Inside, every object is turned into a **path**: a chain of segments
   `{a, b, bulge}` (as in DXF). A circle is a closed path of two CCW half circles,
   an arc is one segment with a positive bulge. A position on the path is a parameter
   `s ∈ [0, n]`; on an arc the fraction is measured by the angle.
   Cutting out, reversing and extending are done once, on the path.
3. The result goes back to **the same type**: line → lines, arc/circle → arcs,
   polyline → polylines (with bulges kept).
4. TRIM and EXTEND work in quick mode: the edges are all objects on visible, thawed
   layers; every click edits the next piece until Enter. TRIM asks the spatial index
   only about the area of the object.
5. FILLET and CHAMFER only for two lines for now; the radius and the distances are
   in `ToolSettings` and hold until the end of the session (like the variables
   FILLETRAD/CHAMFERA).
6. Every edit is one `ReplaceEntitiesCommand`, one undo step; new objects inherit the
   layer and colour of the original.
7. OSNAP modes without an implementation (node, extension, insertion, apparent
   intersection, parallel) left the menu, according to ADR 0007.
8. LENGTHEN moves one end along the path: a position past `n` lets the last segment go
   on. A spline grows straight, as in EXTEND; an elliptical arc along its ellipse, to an angle found by halving.

## Consequences
- A new type of object (e.g. the ellipse in stage 7) needs either a conversion to a
  path or an explicit error "cannot be trimmed".
- FILLET of an arc with a line and of a polyline (the "Polyline" option) is further work.
- Tests: `tests/core/model/test_edit_geometry.cpp` (geometry),
  `tests/tools/test_tools.cpp` (tools with `FakeHost`).
