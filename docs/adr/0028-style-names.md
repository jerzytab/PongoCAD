# ADR 0028: Renaming and deleting styles

## Status
Accepted.

## Context
An object keeps a copy of its style and is connected to the table of styles by name. A style the
table does not know is added to it. So changing only the name in the table would detach objects and
bring the old style back, and a deleted style would return with the first object that has it.

## Decision
1. **A change of the table carries a list of names** (`StyleRenames`: old, new). `Document::set…Styles`
   first renames the copies in objects, blocks and in dimension and table styles, then matches them to
   the table. All names change at once, so two styles can swap. Undo uses the reversed list.
2. **Only an unused style can be deleted.** `Document::is…StyleUsed` checks objects, block definitions
   and styles that use a text style. The last one cannot be deleted.
3. **The text and table styles "Standard" are fixed**, as in AutoCAD: DXF requires them. "ISO-25" can
   be renamed and deleted.
4. **The style windows share a bar** (`StyleBar`) and logic (`StyleTableEdit`). Changes from a window
   are one undo step.
5. **In the block editor names are locked**: only a part of the drawing is there.

## Consequences
- Pasting an object copied before a rename adds the style under the old name.
- A style used only in an unused block can be deleted after that block is deleted.
- A style cannot be replaced by another when deleting. Objects are switched beforehand in the
  Properties panel.
