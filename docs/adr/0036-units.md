# ADR 0036: Drawing units (UNITS)

- Status: accepted
- Date: 2026-12-22

## Context

The program showed and read numbers only as decimals, and angles in degrees from the X axis,
counterclockwise. Surveyors work in grads, clockwise and from the north, and some drawings are in metres or
inches.

## Decision

1. `DrawingUnits` belongs to the document and is changed by a command, so Undo works. The geometry does not
   change: units decide only how numbers are shown and read. By default everything looks as before.
2. There are three kinds of angles, as in AutoCAD:
   - a direction (line, text, hatch, `10<50`) is counted from the direction of angle 0 and in the chosen way,
   - a rotation (ROTATE, inserting a block, the angle of an array, an elliptical arc) depends only on the way,
   - a plain angle (the span of an arc, obliquing) depends on neither.
   A tool says with `numberKind()` what it expects, and always gets degrees counted counterclockwise.
3. The notation of numbers was checked with AutoCAD 2027 (RTOS, ANGTOS). Degrees have the sign `°` here
   instead of `d`; both work when typing.
4. `50g`, `45d30'`, `1r` and `N45dE` work with every setting. `<<45` is degrees from the X axis whatever the
   settings.
5. Objects pasted from a drawing in other units are scaled. Without units on either side the scale is 1.
6. DXF stores `$LUNITS`, `$LUPREC`, `$AUNITS`, `$AUPREC`, `$ANGBASE`, `$ANGDIR` and `$INSUNITS`. A file without
   `$INSUNITS` is unitless. In `.pongo` units other than the default need schema 18.

## Consequences

- Changing the insertion unit does not convert what is already in the drawing.
- Dimensions have their own precision in the dimension style and do not depend on UNITS, as before.
- There is no "Lighting" group, because the program draws in 2D.
- Fields of scale, height and oblique angle in the style windows stay decimal.
