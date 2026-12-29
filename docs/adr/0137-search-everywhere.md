# ADR 0137: One search field for the whole program

## Status

Accepted

## Context

Commands could be found in the menu under the logo and in the help, but only commands. Layers were in the list of the
toolbar and settings had to be looked for page by page.

## Decision

- `SEARCH` opens one field over the middle of the window. It finds commands, modes, layers of the drawing, settings and
  recent drawings; a choice starts, sets, shows or opens the thing.
- The shortcut is Ctrl+Shift+K. Ctrl+K stays with hyperlinks, as in AutoCAD. Both can be changed in the settings.
- Titles and names in both languages come first, then descriptions of the help. Accents and the order of words do not
  matter.
- Only what works at the moment is listed: without a drawing there are no layers and no drawing commands, and layers that
  cannot be current are left out.
- Settings are read from the controls of the page of settings, so a new one is found without a list to keep.
- Searching does not end the running command and is not repeated by Enter.

## Consequences

- The page of settings is made at the first search instead of at the first visit to the settings.
