# ADR 0020: Editor and management of blocks

## Status
Accepted.

## Context
A block needs corrections after it is made, and all its inserts should change together. An
insert may be rotated, mirrored and unevenly scaled, so editing right on the drawing would need
reversing transformations that not every object survives.

## Decision
1. **The contents of a block open as a separate `Document`** (`blockContents`) with the base point
   at 0,0 and the tables of the drawing. During editing it takes the place of `document_` and
   `undoStack_` in `MainWindow`, so all tools work, and the drawing waits untouched in
   `blockEdit_`.
2. **Saving is one command on the drawing** (`applyBlockContents`): the block, new layers, styles
   and other blocks. One UNDO reverts the whole edit.
3. **The block and the blocks that contain it disappear from the list in the editor**, so that a
   block cannot be inserted into itself. Saving checks this anyway.
4. **SAVE during editing** writes the block to the drawing and saves the whole drawing. A new
   drawing, opening and closing the program first ask about the changes in the block.
5. **Only an unused block can be removed.** Renaming covers inserts, also in other blocks.

## Consequences
- The rest of the drawing is not visible in the editor.
- Two blocks cannot be edited at once, nor can an inner block be entered from the editor.
- The automatic copy saves the drawing without changes not yet saved in the block.
- A layer removed in the editor stays in the drawing, because other objects may use it.
