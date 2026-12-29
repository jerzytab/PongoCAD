# ADR 0127: Remembered arrangement of the window

## Status

Accepted

## Context

Toolbars and panels went back to their places with every start of the program. Only the calculator and the chat kept
their side, each in its own way. A toolbar closed by the user came back when another drawing was shown.

## Decision

- The place and size of the window, toolbars, panels and the command line are saved when the window closes and used
  with the first drawing after the next start. Panels that were open are opened again, except help.
- The start page, the settings and the clean screen hide parts of the window. The arrangement from before is kept
  meanwhile and put back as a whole, so what the user has closed stays closed.
- "Restore the Default Layout" is in the Window menu and in the menu of toolbars.
- Only the program itself reads the saved arrangement (`MainWindow::restoreArrangement()` called by `main()`), so that
  windows made by tests do not depend on each other.

## Consequences

- `kArrangementVersion` has to be raised when toolbars or panels are added or renamed. Users then get the default
  layout once.
- Locks of toolbars are not remembered.
