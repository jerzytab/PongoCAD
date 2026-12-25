# ADR 0123: Drawing only what changed

## Status

Accepted

## Context

The picture of the drawing is kept between frames ([ADR 0004](0004-canvas-scene-cache.md)), but any change drew all of it again. With
50 thousand objects on the screen that is about 90 ms, for every step of panning and every line drawn. With
everything selected it was 600 ms, because of the dashes, the glow and the grips of each object.

## Decision

- **Panning** by whole pixels moves the kept picture and draws only the strips that came into sight.
- **A change of objects** draws again only the rectangle where they were and are. `Document` remembers the areas of
  its latest changes. `Document::changedArea(revision)` tells nothing when anything else changed too (a layer, a style),
  and then all is drawn, so a new kind of change is safe without doing anything.
- **A change of the selection** does the same with the objects selected and no longer selected.
- More than 2000 selected objects are drawn in the colour of the selection, without dashes and a glow.
- More than 100 selected objects have no grips, as with `GRIPOBJLIMIT` in AutoCAD.
- Previews of commands show at most 2000 objects, taken evenly from the whole selection.

## Consequences

- Sheets are always drawn whole, as are views at a fractional scale of the screen after a change of objects, and drawings
  that have linetypes with texts or shapes: these reach out of the bounds of their objects.
- An object must be drawn within its search bounds and a few pixels around them. That was already needed to find what
  is on the screen; now breaking it also leaves traces behind.
- Two tests compare the picture with one drawn anew.
