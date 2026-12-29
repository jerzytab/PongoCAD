# ADR 0013: Hatches

## Status
Accepted — stage 7, part four (7d).

## Context
A section should be hatched with one click inside it, also when its outline is made of
separate, crossing lines and arcs. Files from AutoCAD have their own patterns, which must
not be lost.

## Decision
1. **`Hatch` is loops, a pattern, a scale, an angle and an origin.** Loops are closed
   polylines with arcs, and the inside is given by the even-odd rule: a loop in a loop is
   a hole. An ellipse in the boundary is replaced by a chain of arcs.
2. **A pattern is families of lines as in a `.pat` file** and is stored in the object, not
   only by name. No lines means a solid fill. The program has 16 patterns in millimetres.
3. **Lines of a pattern are computed by `patternLines()`** from a given window and with a
   limit. Drawing, picking and exploding use it. When lines are denser than every 2 pixels,
   we draw an even shade.
4. **`RegionFinder` finds the boundary**: it cuts curves where they meet, builds a graph and
   walks around its faces. Dangling ends and bridges do no harm. `HatchBoundary` first
   searches near the point and widens the neighbourhood only when the area leaves it;
   the result is the same as for the whole drawing.
5. **HATCH** fills the area around a point without the objects inside (like
   HPISLANDDETECTION = 1) and avoids texts. Hatches, points and dimensions are not
   boundaries. A pattern too dense or too sparse is refused with a hint.
6. Hatches are drawn under the rest of the drawing and give way to other objects when
   picking. MIRROR reflects the boundary but not the pattern (like MIRRHATCH = 0).
7. `.pongo` has `schema_version` 5. Older files read without changes.
8. **DXF**: libdxfrw does not read the lines of a pattern and writes neither them nor
   boundaries of polylines. The adapter reads them straight from the file and adds them
   after writing.

## Consequences
- A hatch is not associated with its boundary: after a change of it one has to move the
  grips or hatch again.
- The boundary must close within 0.000001; there is no gap tolerance.
- The gradient came later, in [ADR 0030](0030-gradients.md).
- There is no HATCHEDIT command (the pattern, scale and angle are changed in the
  Properties panel). `.pat` files came later, in [ADR 0069](0069-lin-and-pat-files.md).
