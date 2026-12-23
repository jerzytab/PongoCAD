# ADR 0079: Tables of blocks

- Status: accepted
- Date: 2026-12-23

## Context

A list of sizes ([ADR 0074](0074-parameters-of-blocks.md)) set only lengths. AutoCAD has two such things, lookup tables and tables of properties (BTABLE). Their rows also set angles
and looks, and tell more about the part, e.g. its number.

## Decision

1. **There is one kind of table, `BlockChoice`.** Its columns are lengths, turns and flips. A row can also show a look (`Row::look`, a bit, 0 leaves the look alone) and has texts
   for the descriptions named in `BlockChoice::texts`.
2. **A row is chosen by its name only.** Descriptions are read only in Properties and scripts. Which row is chosen follows from the values; it is not saved.
3. **BLOOKUPTABLE** (BTABLE, LISTAROZMIARÓW, BTABELA) opens the window of the first table. It takes rows copied in a spreadsheet.
4. **DXF is read from both, but written as a lookup table**, with one more lookup parameter for every description. A table of properties needs a network of variables that
   MicroCAD does not have, and a lookup table does the same.
5. **Tables of properties without a column of names** get rows named by their values.
6. **An insert may show a look under a name that the block does not have**, as in the translated samples of AutoCAD. The row of the table then tells which look it is.
7. **The drawing file** needs schema 42 only when a table has more than lengths.

## Consequences

- A table of properties is a lookup table after MicroCAD has saved the drawing. That inserts must match one of its rows is not kept.
- Displacements cannot be in a table; blocks of AutoCAD that have them there are read as ordinary ones.
- No sample of AutoCAD has an angle or a flip in a table. They are written as `UpdatedAngle` and `UpdatedFlip`, with angles in radians and 0 or 1.
- Parameters without a grip in AutoCAD have one here.
- Blocks with constraints are still read as ordinary ones, also when they have a table.
