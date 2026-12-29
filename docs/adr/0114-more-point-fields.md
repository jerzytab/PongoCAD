# ADR 0114: Fields under Tab in more places

## Context
Tab opened boxes for a length and an angle (or a width and a height) of the next point.
Commands with one value, such as the radius of a circle, and dragged grips had none.

## Decision
1. A command may show one field: a length alone, or a turn (`PreviewField::Turn`). Tab then
   stays in it. The typed value still becomes a point, so the tools do not change.
2. A turn is read like the typed angle of ROTATE, not like a direction.
3. A dragged grip shows its numbers as labels of the same kind. `gripReference` says what they
   are measured from: the other end of a line, the vertex before in a polyline, the centre of a
   circle, otherwise the place the grip was taken from.
4. Fields still open only with Tab; without it everything typed goes to the command line.

5. SCALE shows its factor as a length in units of its own (`ToolPreview::fieldUnit`), as there the
   factor is a distance from the base point. A factor shown with the cursor has no limits any
   more, or a typed 0.001 would not fit; a click on the base point itself is refused.

## Consequences
- The number beside a dragged end of a line is now the length of the line, not the shift.
- Not done: grips that change a parameter of a block.
