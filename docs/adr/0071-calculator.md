# ADR 0071: Calculator (QUICKCALC)

## Status

Accepted.

## Context

While drawing one often needs a sum, a half of a distance or a length in other units. AutoCAD has QUICKCALC (Ctrl+8), which can be used in the middle of another command.

## Decision

1. **`core::model::calculate()`** counts expressions: + - * / ^, brackets, `pi`, `ans` (the last result), `mem` (the memory) and functions. Angles are in degrees, as in AutoCAD.
   The evaluator of tables ([ADR 0024](0024-table-formulas-and-styles.md)) stays separate: it works on cells and ranges, this one on numbers and points.
2. **Points** are written `[x, y]`. They can be added, subtracted and scaled, so `([0,0]+[10,20])/2` is the middle of a line. In a point every comma separates; elsewhere a comma
   between digits is a decimal sign.
3. **The panel** is docked on the right, on the left or floats over the drawing; the place is remembered. Beside another panel it becomes a tab. The keys scroll when there is
   little space, because Qt does not dock a panel taller than the free space. It shows the history, keys, the memory and conversion of lengths, areas, volumes and angles.
4. **Values from the drawing**: `CanvasWidget::requestPoints()` takes the next clicks, with object snaps, before they reach the running command, which waits. In a viewport that is
   open the points are those of the model. Esc or the right button gives up.
5. **The result goes to the command line** through `CanvasWidget::typeText()`, as if it was typed. The user confirms it with Enter, so it can still be corrected.
6. QUICKCALC, its shortcut and `'QC` do not end the running command (`MainWindow::runBesideTool()`).

## Consequences

- There are no variables of the user and no lengths in feet and inches (`1'-6"`).
- The history is kept until the program is closed.
- The calculator is not offered in the fields of the Properties panel.
