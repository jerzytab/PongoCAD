# ADR 0030: Gradient fill

## Status
Accepted.

## Context
GRADIENT was in the menu and on the toolbar but did not work, and gradients from DXF became a solid
fill.

## Decision
1. **A gradient is a hatch with the field `Hatch::gradient`** instead of a new kind of object. Finding
   the area, islands, association with the boundary, picking and editing work unchanged. The pattern is
   then solid, and the angle of the gradient is the angle of the hatch.
2. **Five shapes and two colours.** The "INV" variants of AutoCAD are the same shapes with swapped
   colours, so they are not a separate value. The window has a "Swap Colors" button for that.
3. **The layout of colours is computed by `gradientFill()`** from the outline of the area in a system
   rotated by the angle of the gradient. The result is a line or circles with a list of colours; the
   screen, plotting and the samples in the window use it.
4. **Colours of a gradient are plain RGB colours**, without "ByLayer". Monochrome plotting turns them
   into shades of grey.
5. **GRADIENT and HATCH are one tool** with separately remembered angles.
6. `.pongo` has `schema_version` 15. Older files read without changes.
7. **DXF**: groups 450–470 are read straight from the file and added after writing, because libdxfrw does
   not know them. An unknown name of a shape gives a linear gradient.

## Consequences
- The shift is on or off; intermediate values from DXF are rounded.
- The position of the centre and the layout of colours approximate what AutoCAD draws.
- A one-colour gradient from DXF comes in as a two-colour one.
- EXPLODE does not take a gradient apart, like a solid fill.
