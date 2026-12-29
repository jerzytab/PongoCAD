# ADR 0011: Linetypes and lineweights

## Status
Accepted — stage 7, part two (7b).

## Context
Axes, hidden edges and outlines differ on a technical drawing in linetype and
lineweight. Files from AutoCAD also have their own linetypes, which must not be lost
when saving.

## Decision
1. **Linetypes are a table in `Document`** (name, description, pattern as in DXF:
   dash > 0, gap < 0, dot 0). A new drawing has the metric patterns of `acadiso.lin`.
   An import adds its own, and with the same name the pattern of the file replaces ours.
   The table only grows, so it needs no undo.
2. **An object and a layer** have a linetype and a lineweight; an object also has its own
   pattern scale. Lineweights are hundredths of a millimetre, only values of DXF.
   The current settings and the global scale are `LineSettings`, changed by one command,
   `SetLineSettingsCommand`.
3. Copies, offsets, pieces of an exploded object etc. get the look of the original by
   `NewEntitySpec::like()`, so a new attribute needs no changes in the tools.
4. **Division into dashes** is computed by `dashSpans()` in `core` (useful for plotting).
   As in AutoCAD a line starts and ends with a dash, a too short one is continuous, and
   the pattern of a polyline starts again at every vertex. Only the dashes visible on
   the screen are computed. A pattern shorter than 4 pixels is drawn continuous.
5. **The width on the screen** does not depend on the zoom: up to 0.25 mm one pixel, then
   4 pixels per millimetre. LWEIGHT toggles it; it is on by default
   (unlike in AutoCAD), so that a choice is visible at once.
6. `.pongo` has `schema_version` 3. Older files are read with continuous lines.
7. libdxfrw does not write the pattern scale of an object (group 48), so the adapter adds
   it to the finished file.

## Consequences
- Of linetypes with letters and symbols (e.g. `—GAZ—`) only the dashes remain.
- Unused linetypes cannot be removed. `.lin` files came later, in
  [ADR 0069](0069-lin-and-pat-files.md).
- "ByBlock" in DXF is read as a continuous line of default lineweight until blocks come
  (stage 8).
- The layers for axes and hidden edges in a new drawing have CENTER and HIDDEN at once.
