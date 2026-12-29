# ADR 0053: The "Block Definition" window

- Status: accepted
- Date: 2026-12-22

## Context

BLOCK asked in the command line for the name and then the base point. In AutoCAD all settings of a block are in one window and visible before
confirming.

## Decision

1. **BLOCK opens a window** divided as in AutoCAD: name with a preview, base point, objects, behaviour, units, description. There are no questions in the
   command line any more.
2. **A block has traits** (`BlockTraits`): a description, a unit, uniform scaling and the consent to explode. They pass through renaming, the block editor
   and pasting.
   - Uniform scaling guards the scale in INSERT and in the Properties panel.
   - EXPLODE leaves whole a block that does not allow it, and says so.
   - INSERT converts the size from the unit of the block to the unit of UNITS. Blocks without a unit, including all those of old drawings, are inserted
     without conversion.
3. **Picking on the drawing** works as in UNITS: the window closes, the tool `PickPoint` or `PickObjects` asks, and the window comes back with what was
   typed. "Specify On-screen" asks only after OK.
4. **Making a block is in `core`** (`makeBlockCommand`), and the window only collects data. The whole is one UNDO. Viewports do not go into a block.
5. **Saving.** Traits go to `.pongo` in version 26, written only when a block has them. In DXF they are fields of the block record (70, 280, 281) and the
   description (4), as in AutoCAD.

## Consequences

- The window lacks what PongoCAD does not support: orientation of blocks to the layout ("Annotative" came with [ADR 0072](0072-annotative-objects.md)), "Hyperlink...", the Z coordinate and the "Help" button.
- A new block has the unit of the drawing by default, so a drawing with such a block is saved in version 26, unless the drawing is unitless.
