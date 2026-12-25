# ADR 0122: Quick properties

## Status

Accepted

## Context

AutoCAD's `QUICKPROPERTIES` shows a few properties beside the selected objects. The palette of MicroCAD shows all of
them, but takes a side of the window.

## Decision

- A small window over the canvas with **the same rows and editors as the palette**, only fewer. The list of keys is fixed
  in `mostUsed()`; it cannot be customised as in AutoCAD.
- It is **off at first**, so that nothing covers the drawing unasked, and it is a setting of the user, not of the drawing.
- It stands beside the selected objects until the user drags it; then it stays there until the program is closed.
- It goes away while a command runs. Closing it lasts until the next selection.
- Keys pressed in it are not for the drawing: Esc closes it and keeps the selection, Enter gives the keyboard back.

## Consequences

- Inside a viewport the window is in the corner of the canvas, as objects of the model have no place on the sheet.
- It does not follow the drawing when the view is moved.
