# ADR 0100: Finding and replacing texts

## Status

Accepted

## Context

The Edit menu had FIND greyed out, besides links and OLE objects of other programs, which PongoCAD does not have.

## Decision

- `findTexts()` looks through what is seen: texts, cells, dimensions, leaders, attributes and the contents of blocks and
  attached drawings, in the model and all layouts. Layers that are off or frozen are passed over.
- What is calculated (fields, formulas, measured values), lies in a block or on a locked layer is found, but not replaced.
- Case is folded by a small table of our own for Latin, Greek and Cyrillic letters, as the core has no Qt. Letters with
  and without marks are different ("ł" is not "l").
- The window stays open beside the drawing. It looks again before it replaces anything when the drawing has changed.
- Replacing all is one step for undo. Formats and fields of a text stay with the letters that stay.
- `Ctrl+Shift+F` opens it, as `Ctrl+F` turns snapping on and off, like in AutoCAD.
- Copy Link, Paste as Hyperlink, Paste Special and OLE Links are gone from the Edit menu.

## Consequences

- Wildcards came later, behind a check box: `*`, `?` and `#`. A `*` at either end of the text goes up to the edge of
  the word, so that `DN*` finds two places in "DN50, DN100" and not one long one. Inside it takes as little as it can.
- Looking only in the selected objects came later too, behind a check box. Showing a place selects its object, so the
  window remembers what the user selected. The box is cleared when the window closes or another drawing is opened.
- A text shown at an annotation scale is found also when that scale is not the current one.
