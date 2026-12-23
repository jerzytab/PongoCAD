# ADR 0081: Formulas between the dimensions of a block

- Status: accepted
- Date: 2026-12-23

## Context

Dimensions that shape a block ([ADR 0080](0080-constraints-in-blocks.md)) were all set by hand. In AutoCAD's samples many depend on each other, e.g. a gap is a tenth of the width.

## Decision

1. A dimension may have a `formula`, and a block may have `variables`: numbers with a name that only formulas see. A variable is a formula too, which may be just a number.
2. Formulas are read by the parser of the calculator, so they know the same functions, a decimal comma and `2W`. Names come first, the longest one wins, and may have spaces ("Width 1"). Case matters. A name of a function or one that starts with a digit cannot be used. "ans" and "mem" mean nothing here.
3. Formulas see lengths and angles, the latter in degrees, whether measured or not. Mirror images and displacements are left out.
4. A dimension with a formula has no grip, cannot be typed in Properties, set by a script or be a column of a table, and its limits do not matter.
5. `withFormulas()` counts everything in the order of what depends on what. It fails on an unknown name, a circle and a size that is not positive. `tieBlock()` then refuses the change; an insert keeps all the values it had, because one may need another.
6. Values are never read from the file for what has a formula: they are counted again.
7. A name changed in the window of parameters is changed in the formulas as well. When something is removed, formulas keep its last value as a number in brackets.
8. When editing gives a dimension another value, e.g. by scaling everything, formulas are counted again from what is drawn.
9. The drawing file has formulas since schema 44.

## Consequences

- Only dimensions have formulas; lengths that move frames ([ADR 0073](0073-lengths-of-blocks.md)) do not.
- A variable is the same for all inserts. What each should have of its own has to be a dimension.
- DXF got such a block as a plain one until [ADR 0082](0082-constraints-in-dxf.md).
