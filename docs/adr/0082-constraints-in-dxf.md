# ADR 0082: Constraints of blocks in DXF

- Status: accepted
- Date: 2026-12-23

## Context

Blocks shaped by constraints ([ADR 0080](0080-constraints-in-blocks.md)) and formulas ([ADR 0081](0081-formulas-of-blocks.md)) went to DXF as plain ones, and those of AutoCAD were read as plain ones too. AutoCAD keeps constraints in objects that Autodesk does not describe: a network of actions, with a group of constraints, variables and dependencies that join them with the objects.

## Decision

1. `DxfConstraints` reads and writes that network, `DxfDynamicBlocks` joins it with the graph of the block. The layout was learnt from files that AutoCAD writes.
2. Reading is exact or none. When there is something not known in the network, or what was read does not give the drawn shape, the block stays a plain one and its inserts keep their shapes.
3. There are two layouts of the group of constraints: up to the format of 2010 each constraint is whole, later the kinds come first. Both are read. We write the older one, since our DXF is of 2007.
4. Hidden dimensions of AutoCAD become parameters with a formula; those that never change have just a number, and Properties do not show them. Dimensions of zero become constraints. Construction lines that constraints need go to the layer "Construction", which is off.
5. A dimension with a formula is written as a parameter that inserts do not show.
6. AutoCAD takes only letters, digits and "_" in names and does not care about case, so names are changed when written: "Width 1" becomes "Width_1".
7. Values that a formula depends on are listed in the order of the formula. AutoCAD silently removes a dimension when they are not.

## Consequences

- AutoCAD changes our blocks by itself: checked by its audit, and by setting new dimensions there and comparing the shapes.
- Constraints of points, texts, inserts, ellipses and polylines with bent sides cannot be written, nor formulas that use a length without a measure. Such blocks still go as plain ones.
- Constraints that MicroCAD does not have (symmetry, smoothness, a point at an angle) keep a block of AutoCAD plain.
