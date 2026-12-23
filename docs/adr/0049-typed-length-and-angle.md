# ADR 0049: Typing a length and an angle in fields on the drawing

- Status: accepted
- Date: 2026-12-22

## Decision

1. A tool marks in `ToolPreview` which labels can be typed (`PreviewField`) and from which point they are measured. The canvas does
   the rest, so tools still get only a point.
2. Only Tab opens the fields; without it numbers go to the console. Next Tabs move between the length and the angle. A number typed
   before the first Tab becomes the length. A typed value holds, and the cursor still sets the other. Enter or a click puts the point
   and closes the fields.
3. In the fields a comma is a decimal separator; coordinates `60,20` are typed in the console. A rectangle has a width and a height.
4. A typed angle goes before snapping and tracking. Without a typed length the point is the projection of the cursor on the
   direction, always on the typed side.
5. The angle is absolute, in the units and from the zero direction of the drawing (UNITS).

## Limits

- Grips and the circle have no fields yet; a radius is typed in the console.
