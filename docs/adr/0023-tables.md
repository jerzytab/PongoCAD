# ADR 0023: Tables

## Status
Accepted.

## Context
A parts list and a data plate are rows and columns of texts. AutoCAD uses ACAD_TABLE for this: a
very complex object that libdxfrw does not know. Without AutoCAD one cannot check whether it
accepts an ACAD_TABLE written by us, and a file with a wrong object might not open at all.

## Decision
1. **A separate type `geo::Table`**: the upper left corner, widths of columns, heights of rows and
   texts of cells. A text wraps to the width of the column, and the row grows with it. The first
   row may be a title over the whole width.
2. **Editing in a window with a grid** (`TableDialog`). TABLE opens it before the place is picked,
   TABLEDIT and a double click open it for an existing table. `\P` starts a new line.
3. **To DXF a table goes as an INSERT of a block `*T…` with its picture**, which every program
   shows. The cells go in the extended data of the PONGOCAD application.
4. **When reading**, ACAD_TABLE and our INSERT become a table if the texts and the frame agree with
   the block. Otherwise the block with the picture stays. `DxfTables` reworks the file before
   reading and after writing, like `DxfAttributes`.
5. **The `.pongo` format has version 12.** Older files have no tables.

## Consequences
- In AutoCAD our table is a block: it is visible, but its cells are not edited as in a table.
- Large tables, merged cells, formulas and styles are described in [ADR 0024](0024-table-formulas-and-styles.md).
- An ACAD_TABLE with blocks in cells stays a block. Colours, lineweights and separate text heights
  of cells from AutoCAD are lost in the conversion to a table.
