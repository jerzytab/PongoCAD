# ADR 0172: Notes pinned to objects

## Status

Accepted.

## Context

Remarks from a building site or a check are written on paper or in mails, where nobody knows which object they are about or whether they are done.

## Decision

1. **A note is no object.** It is kept beside the objects in the drawing, with their numbers, a text, a state (to do, in progress, done), a photo, its author and time. So it is never
   printed, selected or copied by accident, and it stays when its objects are erased, as erasing may be the very thing it asked for.
2. **A pin with the number** stands at the upper right corner of its objects and follows them. It has the same size at every zoom. Clicking it opens the list of notes.
3. **The photo stays in its file** and the drawing keeps the path, as with images. `ETRANSMIT` packs it. Photos inside a drawing would make every save and every version in git as
   large as all of them.
4. **The report in PDF** has the notes on the list, each with its part of the drawing, the objects framed, and its photo.
5. **Only `.pongo` files keep notes** (schema 68). Saving to DXF or DWG says that they are left out.

## Consequences

- When two people add notes in two branches, merging keeps both and gives the second one another number.
- An object taken apart or joined gets another number, and its notes stay where it was.
- In the block editor there are no notes: an object of a block stands in many places.
