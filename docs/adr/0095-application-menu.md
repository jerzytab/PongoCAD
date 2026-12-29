# ADR 0095: Application menu with pages of options

## Status

Accepted

## Context

The menu under the logo looked like that of AutoCAD, but its arrows led nowhere, its search did nothing, and Import and
Publish had no commands.

## Decision

- `ApplicationMenu` knows only rows, pages of options and what each one runs. `MainWindow::showApplicationMenu()` fills
  it when it opens, so what cannot be used now is greyed out with the reason.
- Pointing at a row shows its page after 120 ms, because the way to the options may lead over other rows. A row without
  options shows the recent drawings.
- Only what works in 2D is listed. There are no DWF, DGN, 3D, sheet set or e-mail entries.
- The search lists commands with their description from the help.
- New commands: `IMPORT` pastes the model of a `.pongo` or `.dxf` file where it is there, in the units of the drawing;
  `EXPORTDXF` saves a copy and leaves the drawing with its own file, unlike `SAVEAS`; `PUBLISH` writes all layouts to
  one PDF.

## Consequences

- A new option is one line in `MainWindowApplicationMenu.cpp`.
- Sheets of an imported file are left out.
