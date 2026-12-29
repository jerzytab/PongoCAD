# ADR 0120: Hiding objects, selecting what touches, texts in a line, solids

## Status

Accepted

## Context

These are the commands left from the comparison with the list AutoCAD publishes: `HIDEOBJECTS`, `ISOLATEOBJECTS`,
`UNISOLATEOBJECTS`, `TEXTALIGN`, `FS` and `SOLID`. Solids of DXF files were skipped until now.

## Decision

- **Hidden objects** are a set of ids in the drawing. It is a way of looking, like the shown look of a block: not a
  change, not undone and not saved. All that finds objects through `queryEntities()` leaves them out: the canvas, snaps,
  viewports and prints. What is drawn while others are isolated is in sight.
- A button on the status bar is there only while something is hidden, and shows everything again.
- **`FS`** takes two objects as touching when they cross or an end of one lies on the other. Texts count with their
  frames, fills with their outlines. The chain is a choice of the command, and `FSMODE` is only another name of it.
- **`TEXTALIGN`** works with the insertion points of texts. Gaps are measured between their frames along the line. A text
  pointed at stays where it is.
- **`SOLID`** makes a solid hatch, as everything filled already is one: no new kind of object. The points are asked for in
  the order of AutoCAD. `SOLID` and `TRACE` of DXF files are read the same way.

## Consequences

- Solids come back from DXF as `HATCH`, and so does a `SOLID` read from a file of another program.
- Texts keep their rotation in `TEXTALIGN`. Leaders and attributes are not aligned.
