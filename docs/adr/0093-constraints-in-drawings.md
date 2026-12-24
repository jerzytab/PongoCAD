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
5. A constraint that the edit goes against on purpose is removed, and the command line tells it: a level line turned with ROTATE, points parted by one command such as FILLET, or anything that cannot hold any more.
6. Dimensions, hatches and leaders follow the objects moved by constraints too, in the same step of undo.
7. What holds within the digits that a number has so far from 0,0 is not touched.
8. The signs are drawn in the current space, not for objects seen very small. CONSTRAINTBAR hides them. They are not printed.
9. The drawing file has them since schema 49; drawings without them stay readable for older versions.

## Consequences

- Dimensions that set the shape, with formulas, still need a block. They come in stage 2.
- Copies, mirrored and pasted objects have no constraints of their own. TRIM and EXTEND move an end that may be tied, and the other object follows it. Both come in stage 3.
- DXF gets no constraints of a drawing until stage 4.
- While an object is being pulled, only it is shown moving; the others follow when it is put down.
