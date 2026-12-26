# ADR 0091: Fields

- Status: accepted
- Date: 2026-12-24

## Context

An area written by hand beside an outline is wrong as soon as the outline changes, and so are a date or a file name in a title block. AutoCAD has fields for this.

## Decision

1. A field is a run of a text (`TextFormat::field`) or a whole cell of a table (`Table::fields`). The content always holds the last value as ordinary letters, so drawing, measuring, selecting and every format of files work without knowing about fields.
2. `core/model/Fields` computes the letters. Fields about the drawing itself (values of objects, title, author, notes, sheets) are written anew after every command, in the same step of undo, as with associative dimensions.
3. The date and the file name are facts the core does not know; the window gives them (`FieldFacts`) when a drawing is opened, saved or plotted, and at `UPDATEFIELD`. Opening does not count as a change of the drawing.
4. An object that is gone shows `####`, an unknown value `----`, as in AutoCAD.
5. A text copied with its object tells about the copy; copied alone, about the same object. Pasted into another drawing without its object it becomes plain letters.
6. Editing the letters of a field by hand, for example in Properties, makes plain text of it.
7. `.pongo` keeps fields since schema 48.

## Consequences

- Texts inside blocks have no fields: all inserts show the same letters, and the objects are of another drawing.
- DXF gets the letters only, and saving says so. FIELD objects of AutoCAD are not read; their last value is.
- Leaders and attributes have no fields yet.
