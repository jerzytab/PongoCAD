# ADR 0116: Editing multilines with the ordinary commands

## Status

Accepted

## Context

A multiline had to be exploded before `TRIM`, `EXTEND` or `OFFSET` ([ADR 0110](0110-multilines.md)), and then it was
separate lines without a style.

## Decision

- The three commands work on multilines through `trimGeometry()`, `extendGeometry()` and `offsetObject()`, so the tools
  know nothing about them. The work is done in `MultilineEdit.cpp`, with the cuts that joints of `MLEDIT` are made of.
- Edges are looked for along the middle of the multiline. Every element then ends where the same edge crosses it, also when
  the edge is slanted or curved. Where the edge does not reach, the element ends straight across.
- Another multiline is one edge with two sides: what stays ends at the near side. The part inside it is removed by a click
  there. `MLEDIT` opens the wall afterwards, if it is to be open.
- A trimmed end has no cap, because the edge closes it. The fill ends there with the outermost elements, and so it does at
  corners made by `MLEDIT`.
- A closed multiline needs two edges, or a click inside another multiline, and becomes an open one.
- An offset multiline has the same width, style and caps and its gaps beside the old ones. When segments vanish because
  there is no room for them, the points are offset like a polyline and the gaps are lost.
- `BREAK` cuts all elements straight across, and the new ends have no caps. A closed multiline loses the part from the
  first point on to the second, as other closed objects do.
- `LENGTHEN` measures along the middle of the elements. The end that moves keeps its shape and cap, so a slanted one stays
  slanted. The length is not given to `DIVIDE` and the like, which need points on one curve.
- `FILLET` with radius 0 makes the corner that `MLEDIT` makes. A multiline has straight segments only, so a larger radius
  is refused.
- `CHAMFER` gives the first multiline one more segment, the slanted one, and then makes the same corner with the second.
  The distances are measured along the middles of the elements. A chamfer too small for the inner lines is refused.
- For both commands an ordinary line is a multiline with one element. The multiline ends at it, or gets the slanted
  segment, and the line reaches its farther side and closes the end. Arcs and construction lines are refused.
- In a corner the outermost elements always meet, also when one multiline has fewer of them. The
  lines between them then end on the diagonal of the corner.

## Consequences

- A corner is still two multilines, each with its own style.
- An offset is measured from line to line: walls 10 wide moved by 10 touch.
- Extending a multiline draws again what a joint took away at that end.
