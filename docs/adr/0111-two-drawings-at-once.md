# ADR 0111: Two drawings at once, and the Window and Help menus

## Status

Accepted

## Context

The Window menu had greyed out commands that tile windows, and the Help menu led to pages of Autodesk. Drawings are in tabs
and `MainWindow` works on one of them; the others wait in `drawings_`.

## Decision

- Two drawings can be seen side by side or one above the other (`TILEVERTICAL`, `TILEHORIZONTAL`). The menu says it in plain
  words, because "tile horizontally" is read both ways.
- There is still one active drawing. The other one has a canvas that only shows it, right from `drawings_`: the wheel and the
  middle button move its view, and a click makes it the active one. The panes then change places, so nothing moves on the
  screen, and the rest of the program knows nothing about it.
- The side canvas lets go of its drawing before the list of drawings changes (`detachSideDrawing()`).
- Removed: cascading and arranging icons, which make no sense with tabs, the pages of Autodesk, and language packs,
  the performance analyzer and privacy settings from the menu under the question mark.
- `REPORTBUG` opens the issues of the repository in the browser. `SHORTCUTS` opens the settings of keyboard shortcuts.

## Consequences

- At most two drawings are seen. A command cannot go from one to the other: a click there ends it, as changing a tab does.
- The tiling is not remembered after the program is closed.
