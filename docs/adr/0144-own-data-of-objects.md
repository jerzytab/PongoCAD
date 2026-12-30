# ADR 0144: Own data of objects

## Status

Accepted

## Context

A plot has a number, an owner and an area, a pipe has a diameter and a year. Until now only blocks could tell such things,
with attributes, which are texts in the drawing. GIS files need them for any object.

## Decision

- The drawing has sets of fields, made in the window of `DATASETS`. A field is a text, a number, a date, a list to choose
  from, or yes/no. An object can have several sets, and has only those that it was given.
- Data are filled in in Properties, for all the selected objects at once. The sets that all of them have are shown.
- Objects keep values by the names of sets and fields, always as text in one form: numbers with a point, dates as
  2026-12-30. So pasting between drawings needs no numbers to be matched, and a value is not lost when the set in the other
  drawing is different. The cost is that a new name of a set or a field changes all the objects that have it.
- Pasted objects bring their sets. A set that is there already keeps its fields and only gets the missing ones.
- Deleting a field, or giving it a kind that its value does not fit, deletes the values. The program says in how many
  objects, and undo brings them back.
- In `.pongo` files data come with schema 63. In DXF the values are extended data of the application `PONGOCAD_DATA`, and
  the sets are records in a dictionary of the drawing, so that other programs keep both without knowing them.
- `COMPARE`, `HISTORY` and `COMMIT` tell which value has changed. `LIST` shows the data.
- `FILTER` compares numbers and dates by their order, and finds what is not filled in.
- A field in a text or in a cell of a table can show a value of the data. It keeps the names of the set and the field and
  goes with the new ones. Drawings with such fields need schema 64, and DXF gets their letters only.
- `DATAEXTRACTION` lists the objects of a set, one in a row, with their lengths and areas if wanted. Numbers in texts are
  sorted by value, so that plot 2 comes before plot 10.

## Consequences

- An object can have about 15 kB of data in DXF, which is the limit of the format. Values that do not fit are left out of
  the DXF file, without a message.
- A list made by `DATAEXTRACTION` does not follow later changes, as those of blocks do not.
- Copies, and the pieces of a split object, have the same data as the original.
