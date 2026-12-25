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
- **While the wheel turns** a drawing that takes 40 ms or more to draw is shown as its last picture, enlarged or reduced.
  It is drawn sharp 150 ms after the last turn. Quick drawings are always sharp.
- More than 2000 selected objects are drawn in the colour of the selection, without dashes and a glow.
- More than 100 selected objects have no grips, as with `GRIPOBJLIMIT` in AutoCAD.
- Previews of commands show at most 2000 objects, taken evenly from the whole selection.

## Consequences

- On a sheet the views draw only the part of the model behind what is drawn again. Moving the model in a view draws that
  view again. A change of the model draws the whole sheet: any view may show it.
- All is drawn at a fractional scale of the screen after a change of objects, and in drawings that have linetypes with texts or shapes: these reach out of the bounds of their objects.
- An object must be drawn within its search bounds and a few pixels around them (on a sheet, half of the thickest line). That was already needed to find what
  is on the screen; now breaking it also leaves traces behind.
- Tests compare the picture with one drawn anew.
