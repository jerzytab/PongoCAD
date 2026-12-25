# ADR 0110: Multilines

## Status

Accepted

## Context

Walls, roads and pipes are drawn as parallel lines. `MLINE`, `MLSTYLE` and `MLEDIT` were the last things missing in the
Modify menu ([ADR 0108](0108-modify-menu.md)), and multilines of DXF files were skipped.

## Decision

- `model::Multiline` is an entity of its own: points, scale, justification, a copy of its style and cuts. It is in
  `core/model`, not in `core/geometry`, because the lines have colors and linetypes.
- `pieces()` makes the lines, arcs and fill of it. Everything else (painting, snapping, hatching, exploding, distances)
  uses the pieces, so a multiline needs no code of its own there.
- A cut is measured along its line from where the line starts in the segment, as in DXF. Moving a vertex leaves gaps where
  they were. Removing a vertex removes the gaps of the two segments that become one.
- Joints of `MLEDIT` are made of cuts. Where a multiline ends at another one, its last point moves to the farthest line and
  the others are cut. Closed multilines cannot end, so tees and corners refuse them.
- As in AutoCAD, gaps do not go through the fill, and what joins the outermost lines has the color of each on its half.
- The pictures in the window of `MLEDIT` are drawn by the functions that do the work.
- .mcad: schema 59, written only for drawings that have multilines or changed their styles.
- DXF: `MLINE` and `MLINESTYLE` go through libdxfrw as marked texts, like wipeouts. Lines of a style are written from the
  greatest offset, as AutoCAD keeps them.

## Consequences

- `OFFSET`, `TRIM` and `EXTEND` came later, in [ADR 0116](0116-editing-multilines.md). `FILLET`, `BREAK` and `LENGTHEN` do not
  change multilines. They have to be exploded first, or edited with `MLEDIT`.
- Scale and justification for new multilines are not saved in the drawing.
- `DxfAdapter.cpp` outgrew the usual object files of Windows and is compiled with `-mbig-obj`.
