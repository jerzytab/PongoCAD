# ADR 0115: Centre marks, gaps in dimensions and viewports that follow objects

## Status
Accepted.

## Context
Dimensions, hatches and strokes of slopes follow the objects they describe (ADR 0026, ADR 0061). Lines of DIMCENTER,
gaps made by DIMBREAK and viewports with the shape of an object stayed behind when the object changed.

## Decision
1. **The same mechanism**: three more fields of `Entity::links`. No new kind of object, so a centre mark is still six
   lines that can be changed one by one.
2. **A line of a centre mark** (`centred`) keeps the circle or arc and the distances of its ends from the centre. What
   reached past the circle still does by as much; what is inside keeps its size as long as it has room. A line may be
   lengthened or moved along itself; one that no longer points at the centre is let go.
3. **Gaps** (`crossed`) are computed anew for the listed objects when they or the dimension change. An object out of the
   way stays on the list, so its gap comes back. Pieces of an object that was cut are found by the old gaps.
4. **A viewport** (`frame`) has the outline of the object. A moved object takes along what the viewport shows; a reshaped
   one uncovers more or less of the model, which stays in place. A viewport moved alone is let go.
5. **Followers of followers**: after lines or viewports have followed, the document is asked once more, so that a
   dimension on a centre line or on what a viewport shows comes along in the same undo step.
6. **Only a command links lines and viewports**, never drawing one that happens to fit. The property "Associative" shows
   up for them when there is something to follow.
7. **The `.pongo` format has version 60** when a drawing has such links. In DXF lines of centre marks have our mark; gaps
   and viewports find their objects by geometry.

## Consequences
- Drawings made earlier follow after DIMBREAK is run again or "Associative" is turned on.
- A centre mark of an arc of a polyline or of a circle in a block follows nothing.
- An object drawn across a dimension later makes no gap until DIMBREAK is run again, as in AutoCAD.
- Deleting the object of a viewport leaves the viewport with its shape. AutoCAD deletes both.
- A rectangular viewport made from an object does not follow it after DXF: it cannot be told from one with a border.
