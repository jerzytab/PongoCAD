# ADR 0022: Leaders

## Status
Accepted.

## Context
A label with an arrow that points at an element is one object: an arrowhead, a line with bends
and a text. AutoCAD has two: the old LEADER with a separate MTEXT and the newer MULTILEADER.
libdxfrw knows only LEADER, and does not write the handle of the text (group 340).

## Decision
1. **A separate type `geo::Leader`**: points (the first is the arrowhead), a text and its rotation.
   The picture follows from the points and the style, as in a dimension: `parts()` returns the
   same `DimensionParts`, so drawing, picking and exploding are shared.
2. **The look comes from the dimension style** (text, arrowhead, gap, scale). There is no separate
   leader style. The arrowhead is always closed, also in a style with ticks.
3. **The text stands on the side to which the last segment runs**, behind a short line as long as
   the arrowhead.
4. **MLEADER** (MLD): arrowhead, next points, Enter, lines of the label. `U` takes back a point.
5. **DXF: LEADER and MTEXT.** After writing, `completeFile()` links them with group 340. When
   reading, a pair becomes one object only if the drawing does not change by that. Otherwise the
   arrow and a separate text stay.
6. **The `.pongo` format has version 11.** Older files have no leaders.

## Consequences
- MULTILEADER is described in [ADR 0027](0027-multileaders.md).
- A spline-shaped LEADER is read as a polyline path, and one without an arrowhead as a polyline.
- The line is not associated with the element it points at: it does not follow it.
