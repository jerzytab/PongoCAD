# ADR 0097: Editing polylines (PEDIT)

## Context
The entry Modify > Object > Polyline did nothing. AutoCAD's PEDIT walks from vertex to
vertex with Next and Previous, and keeps in the file which vertices the fitting added.

## Decision
1. The geometry is in `core/model/PolylineEdit.hpp`, pure functions on `Polyline`; the tool
   makes every change one `ReplaceEntitiesCommand` that keeps the id of the object.
2. A line or an arc is turned into a polyline as soon as it is selected, without asking.
3. Vertices are chosen by clicking near them instead of stepping through them. A new one splits
   an arc without changing it, bends a straight segment, or goes past an open end.
4. "Fit arcs" takes at every vertex the direction of the circle through it and its neighbours,
   and joins two vertices with one arc when it can, otherwise with two that meet smoothly.
5. The vertices added by the fitting are ordinary ones. "Straighten" therefore leaves them;
   Undo brings the old shape back.

## Consequences
- Not done: width of polylines (the model has none), the spline of AutoCAD (there are real
  splines), many polylines at once, joining over a gap.
- A change of the number of vertices drops the constraints of the polyline, as elsewhere.
