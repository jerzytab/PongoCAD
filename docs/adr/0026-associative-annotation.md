# ADR 0026: Associative dimensions and hatches

## Status
Accepted.

## Context
A dimension and a hatch kept only copies of points. After a change of the object they stayed in
the old place and had to be drawn again.

## Decision
1. **`Entity::links`** says what an object follows. A dimension has up to three anchors: an object
   and a place on it (end, middle, vertex, quadrant, intersection of two objects, a point in a
   block, a side of an angle). A hatch has a list of the objects that bound it.
2. **Anchors are found by geometry** (`linksOf()`), not by the tool: it looks for objects under the
   points of the dimension and along the boundary. Copies are linked among themselves the same way
   (COPY, ARRAY, clipboard), and so are objects read from DXF.
3. **`UndoStack` tracks the changes.** The document notes the objects touched, `followers()` computes
   the new state of dimensions and hatches, and the correction goes to the same undo step. No
   command has to know about it.
4. **A trimmed or filleted object keeps its identifier** (`NewEntitySpec::keeps`). A cut-off end and
   the parts of an exploded object are found by position.
5. **A hatch chooses its area by the boundary shared** with the previous one, so when a wall is moved
   it stays on its side. When the area opens, the link disappears and the hatch stays.
6. **Breaking the link**: moving the dimension or hatch alone, or the property "Associative" = No.
   "Yes" links again with what the object lies on.
7. **The `.pongo` format has version 14** (`links`). DXF has only a mark in the data of the PONGOCAD
   application, and the links are restored by geometry.

## Consequences
- Objects from `.pongo` files of version 13 and older are not associative until the user turns the
  property on.
- A point of a dimension that lies somewhere on a line, outside the places of point 1, is not linked.
- AutoCAD does not see our links. From its files we link associative hatches (group 71) but not
  dimensions (DIMASSOC).
- The preview while dragging computes the result on a small copy of the drawing (`followersOf()`), for
  at most 200 dimensions and hatches. The rest is corrected after the change is confirmed.
- Leaders and changes of block definitions are not covered.
