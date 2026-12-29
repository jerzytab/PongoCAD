# ADR 0029: Revision cloud and chamfering arcs

## Status
Accepted.

## Context
REVCLOUD was in the menu but did not work. CHAMFER accepted only lines and straight segments of
polylines.

## Decision
1. **A cloud is an ordinary polyline with arcs** (`makeRevisionCloud()`), without a new kind of
   object. All editing commands, saving and DXF work on it.
2. **The arcs are equal and end at the corners of the outline.** A turn under 20° is not a corner, so a
   polyline that imitates a curve does not get an arc on every segment.
3. **Arc length 0 means "choose"**: about 24 arcs per cloud, whatever the scale of the drawing.
4. **Shapes**: rectangle, polygon and object. An object turns into a cloud and keeps its layer and
   identifier.
5. **A chamfer distance on an arc is counted along the arc** from the corner. An arc that does not
   reach the corner is first extended along its circle.
6. **CHAMFER with the "Polyline" option also cuts corners at arcs.** A smooth transition of an arc into
   a line is not a corner.

## Consequences
- The program does not remember that a polyline is a cloud, so the arc length cannot be changed later.
- There is no freehand drawing of a cloud.
- CHAMFER does not accept circles, ellipses or splines. FILLET with the "Polyline" option still changes
  only corners between straight segments.
