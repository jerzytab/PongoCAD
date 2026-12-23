# ADR 0045: Parallel and Apparent Intersection modes

- Status: accepted
- Date: 2026-12-22

## Decision

1. Both modes work on lines and arcs on which the cursor rested for half a second (`HeldCurve`), as tracking works on points. We
   remember the last four; a new command starts from zero. A held object has a mark of two strokes.
2. Parallel adds to tracking the rays from the previous point along the held lines, so they cross the other rays.
3. Apparent Intersection looks for the place where two held objects would cross if extended: lines without an end, arcs as full
   circles.
4. Nothing is held at a corner (an end, an intersection): it is not clear which line is meant.
5. Both are off by default, as in AutoCAD.

## Limits

- Ellipses and splines take no part: they have neither a single direction nor a simple extension.
