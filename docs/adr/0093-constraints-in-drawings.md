# ADR 0093: Constraints between objects of a drawing

- Status: accepted
- Date: 2026-12-24

## Context

Constraints worked only in the block editor ([ADR 0080](0080-constraints-in-blocks.md)). In AutoCAD they tie any objects. A drawing is edited by many more commands than a block and has many more objects, often far from 0,0.

## Decision

1. `Document::ties()` is the one place for constraints: of the block being edited, or else of the drawing. So the tools, the undo and the solver are the same for both. `blockBehavior()` still tells whether a block is edited.
2. Each group of tied objects is solved alone, because the time grows with the cube of the number of constraints. In a drawing only the groups of the edited objects are looked at.
3. What was edited stays where it was put. When it cannot stay whole, the points that were not moved give way first: a corner of a rectangle that is pulled goes where it is put, and its neighbours follow.
4. Objects on locked layers never follow.
5. A constraint that the edit goes against on purpose is removed, and the command line tells it: a level line turned with ROTATE, or anything that cannot hold any more.
6. Dimensions, hatches and leaders follow the objects moved by constraints too, in the same step of undo.
7. What holds within the digits that a number has so far from 0,0 is not touched.
8. The signs are drawn in the current space, not for objects seen very small. CONSTRAINTBAR hides them, and the dimensions too. They are not printed.
9. The drawing file has them since schema 49; drawings without them stay readable for older versions.

10. Dimensions that set the shape, their formulas and variables are those of blocks, kept in the same place; the file has them since schema 50. In a drawing they have no limits nor sizes, because there are no inserts to choose a value for. A value is changed by a double click on the dimension, which starts a tool, or in the window of PARAMETERS, whose Apply shows the result at once.
11. Formulas reach further than constraints: a group is also solved when one of its dimensions gets another value, though nothing ties it to the edited objects.
12. Objects copied together (COPY, MIRROR, ARRAY, the clipboard, scripts) are tied as the originals are; what does not hold between the copies is left out. Their dimensions get names of their own, "W_2" for "W", and their formulas count from the copies. What was not copied is still counted from in the same drawing, and becomes a number in another one, where the variables come along.
13. A block made of tied objects takes over their constraints and dimensions, so its inserts can have sizes of their own.
14. TRIM, EXTEND, BREAK, FILLET and the like say which objects they have reshaped (`Command::reshaped()`). Constraints and dimensions of those that are not met any more are removed instead of pulling the other object or bringing the old length back. A point that is now on a piece cut off stays tied there.
15. DXF has them as AutoCAD does: a network like that of a block ([ADR 0082](0082-constraints-in-dxf.md)) in the record of the model or of a layout, and a hidden DIMENSION on the layer "*ADSK_CONSTRAINTS" for every dimension. When read, these objects and the layer are left out; dimensions that are seen stay as ordinary ones. The second line of an angle comes first in its DIMENSION, or AutoCAD silently removes it.
16. Unlike in a block, what is not known on either side is left out alone, and a formula that cannot be kept becomes a number: a drawing is still useful without one of its constraints.

## Consequences

- These dimensions are not the ones of DIMLINEAR: those only follow, and are printed.
- A polyline that gets or loses vertices loses its constraints, because its sides are known by their numbers. Exploding an insert gives objects without constraints.
- Constraints of points, texts, inserts, ellipses and polylines with bent sides do not go to DXF. Symmetry, smoothness and angles by three points do not come from it. Names lose spaces on the way: "Width 1" becomes "Width_1".
- While an object is being pulled, only it is shown moving; the others follow when it is put down.
