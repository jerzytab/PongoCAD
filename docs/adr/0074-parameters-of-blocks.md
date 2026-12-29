# ADR 0074: Parameters of blocks and lists of sizes

## Status

Accepted. Extends [ADR 0073](0073-lengths-of-blocks.md), whose names it changes. [ADR 0075](0075-looks-of-blocks.md) adds several looks.

## Context

A length is not enough for a door: its leaf turns, a left one becomes a right one, its label has to step aside, and its widths come from a catalogue.
A rail gets more balusters when it grows.

## Decision

1. **`model::BlockParameter`** replaces `BlockLength` and has a kind: `Length`, `Turn`, `Flip` or `Place`. Its value in an insert is a `BlockValue`.
   **`BlockAction`** replaces the stretch and has a kind: `Stretch` (points in the frame), `Move` and `Array` (whole objects in the frame).
   An infinite frame takes the whole block.
2. **`model::BlockChoice`** is a list whose rows set several lengths at once. The chosen row is not kept: it is the one the lengths agree with.
   All of it together is `BlockTraits::behavior`.
3. **The order is fixed**, whatever the order of the parameters: stretches and moves at once, then arrays, turns and flips. What lies in a frame is judged by the drawing.
   Parameters and lists whose points lie in a frame go along with it, so the grips stay on the objects.
4. **Grips** (`blockGrips()`): an arrow for a length, a circle for a turn, a double arrow for a flip, a square for a displacement, a triangle for a list.
   A flip changes at one click and a list opens a menu.
5. **In the block editor** BPARAMETER adds a parameter and BACTION an action; each kind also has a `ToolKind` of its own for the buttons.
   BLOCKPARAMETERS (formerly BLOCKLENGTHS) opens the window with limits, BLOOKUPTABLE the one with the list.
6. **Scripts** read and set `parameters` of an insert (formerly `lengths`).
7. **The drawing file** needs schema 37 only when a block has more than lengths with stretches.
8. **DXF** (`DxfDynamicBlocks.cpp`): AutoCAD lists the objects of an action, PongoCAD keeps a frame. When a file is read, the frame is made around the listed objects,
   and is accepted only if it takes just those. The values of an insert are found from the points AutoCAD keeps (`valuesShownAs()`), and are accepted only if the block then looks like its `*U` copy.
   Otherwise the block or the insert is read as an ordinary one that looks right.

## Consequences

- Blocks with alignment, scaling, polar parameters or constraints are read as ordinary ones.
- The window edits one list; a block from AutoCAD may have several, and all of them work and are kept.
- A list sets lengths only, not angles or sides.
- An array goes along its length only, in one row.
