# ADR 0024: Formulas, styles and merged cells of tables

## Status
Accepted. Adds to [ADR 0023](0023-tables.md).

## Context
The first tables had only texts and one height of letters. Data larger than 16 kB did not fit in
a DXF object, so a large table came back from the file as a block.

## Decision
1. **A formula is a text that starts with `=`**, as in a spreadsheet: operations, brackets, cells
   (`B2`), ranges (`B2:B9`) and the functions SUM, AVERAGE, COUNT, MIN, MAX (also by their
   Polish names, SUMA, ŚREDNIA, LICZBA). The model keeps the formula, and the result is computed
   when drawing. An error shows as `#BŁĄD!` or, in the English program, `#ERROR!`. Inserting
   and deleting a row or a column shifts the addresses in formulas.
2. **A table style** (`geo::TableStyle`, the TABLESTYLE command) is copied to a table like a
   dimension style to a dimension. The document keeps the copies in step with the list. A table
   has its own scale and may have its own alignment.
3. **Merged cells** are rectangles `CellBlock`. The text belongs to the upper left cell.
4. **Data in DXF is divided into parts of 16,000 bytes**: the first on the INSERT, the next ones
   on the lines and texts of the `*T…` block. When one is missing, the block with the picture stays.
5. **The `.pongo` format has version 13.** Tables from older files get the style
   "Tabela <text style>".

## Consequences
- Unused table styles and the choice of the current style do not pass through DXF.
- DXF files with the first, unreleased version of table data are read with the table as a block.
- Colours and lineweights of single cells are still not supported.
