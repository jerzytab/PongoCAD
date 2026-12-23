# ADR 0073: Lengths of blocks

## Status

Accepted. The first part of dynamic blocks. [ADR 0074](0074-parameters-of-blocks.md) adds other parameters and actions and renames what is described here.

## Context

A door 80 wide and a door 90 wide are one symbol, but need two blocks, or an insert that is exploded and no longer a block.
AutoCAD has dynamic blocks: a parameter in the block, actions tied to it, and grips on every insert.

## Decision

1. **`model::BlockLength`** is a part of the traits of a block: a name, a start and an end, limits (least, most, step or a list of sizes) and its stretches.
   A stretch is a frame and a factor: every point of an object inside the frame moves along with the end. No object numbers are kept, so editing the block does not break it.
2. **An insert with lengths of its own** points to a variant: a `BlockDefinition` with the same name made by `withLengths()`, which knows its `original` and its `lengths`.
   Drawing, printing, snapping, dimensions and exploding see an ordinary block. Only the original is in the table of the document; code that compares blocks asks `definitionOf()`.
3. **A changed definition** gives every insert a new variant with the same lengths, matched by name and fitted to the new limits. Commands that change blocks keep the old inserts to undo.
4. **Several lengths at once** are one `stretchGeometry()` with many frames, judged by the points as they were drawn, so the order does not matter.
5. **The block editor** holds the lengths in `Document::blockLengths()`; nullptr means an ordinary drawing. BPARAMETER adds a length, BACTION a stretch, BLOCKLENGTHS opens the window with limits.
6. **An insert** is changed with arrow grips, in the Properties panel (group "Lengths") and from scripts (`lengths`).
7. **The drawing file** has them since schema 36. **DXF**: `DxfBlockLengths.cpp` adds to the finished file what AutoCAD keeps: an `ACAD_EVALUATION_GRAPH` with linear parameters,
   their grips and stretch actions for the block, an anonymous block `*U1` for each set of lengths, and `AcDbBlockRepresentation` with the values for each insert.
   Other programs show the `*U` blocks. AutoCAD finds no errors in such files and resets the inserts to the drawn lengths.

## Consequences

- Blocks from AutoCAD with other parameters or actions, or whose actions leave out objects inside the frame, are read as ordinary ones that look right.
- An insert whose start was pulled alone is ordinary too: here the start of a length moves only when it grows both ways.
- The frame takes every object with a point in it.
- Lengths do not follow objects moved in the block editor.
- A length is counted in the units of the block, whatever the scale of the insert.
