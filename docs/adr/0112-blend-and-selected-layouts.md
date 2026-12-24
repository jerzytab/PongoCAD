# ADR 0112: Blending curves and selected layouts

## Status

Accepted

## Context

After [ADR 0111](0111-two-drawings-at-once.md) the last greyed out entries were `BLEND`, on the toolbar, and three in the
menu of the layout tabs.

## Decision

- `BLEND` makes an ordinary spline, a single Bezier piece: of degree 3 when only the directions are kept, of degree 5 when
  the curvature is kept too. It does not follow the objects later, as in AutoCAD.
- Next to a tight arc the steps of the smooth one are shortened, or the control points that give the curvature would throw
  the curve far aside.
- Layouts are selected by Ctrl or Shift and a click on a tab, or all by `SELECTLAYOUTS`. The selection belongs to the window,
  not to the drawing; showing another layout ends it.
- `PRINT`, `EXPORTPDF` and `PUBLISH` take the selected layouts. On a printer each one is a job of its own, as the sheets may
  differ in size. Deleting them is one step to undo.
- Docking the tabs above the status bar is not needed; both entries are removed.

## Consequences

- No command is greyed out as missing any more.
- Page setup still changes one layout at a time.
