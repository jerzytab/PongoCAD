# ADR 0113: Many polylines at once, gaps and splines in PEDIT

## Context
PEDIT (ADR 0097) changed one polyline, joined only ends that meet, and set one width for all
segments (ADR 0098). Outlines from other programs often consist of hundreds of loose lines
with small gaps.

## Decision
1. The tool keeps a list of objects. Options that need no click (close, open, join, width, fit,
   straighten, spline, reverse) work on all of them as one undoable command. An object that
   cannot be changed that way stays as it is.
2. `core/model/PolylineEdit.hpp` has `joinedPolylines(pieces, gap)`. Ends are paired from the
   closest pair up, so a large gap does not take an end away from its real neighbour. Two
   straight segments are extended or trimmed to their corner when it is within the gap;
   otherwise a straight segment is added. AutoCAD asks which of the two ways to use.
3. The gap is remembered for the next join in the same run of the program.
4. The width of one segment is chosen by clicking the segment, with a start and an end width.
5. "Spline" makes a real spline with the vertices as control points and ends the command, as
   the object is a polyline no more. AutoCAD keeps a polyline with a hidden frame.
6. The plot style list on the properties toolbar is gone: there are no plot styles, and a black
   and white print is set in the page setup.

## Consequences
- The width and the arcs of a polyline are lost when it becomes a spline.
- Not done: joining splines and elliptical arcs in PEDIT; JOIN does that.
