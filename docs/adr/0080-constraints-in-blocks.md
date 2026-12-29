# ADR 0080: Constraints and dimensions that shape a block

- Status: accepted
- Date: 2026-12-23

## Context

Actions of parameters (ADR 0073, 0074) move what lies in a frame. A steel section, a window with three lines or a hexagon bolt needs too many frames: AutoCAD builds them with constraints. Its sample blocks use coincident points, horizontal, parallel, perpendicular, collinear and tangent lines, equal lengths and radii, middles, centres and one fixed point, together with distances, angles and radii.

## Decision

1. `BlockBehavior::constraints` says what always holds. A constraint names one or two places: an object, a side of a polyline, and the curve itself, an end, the middle or the centre. The middle of AutoCAD's "midpoint" is such a place, so it needs no kind of its own.
2. A dimension is a `BlockParameter` with a `measure`: a length, or a turn when it measures an angle. So Properties, limits, steps, sizes, tables, grips, looks and scripts work with it as with any other parameter. Its value is the measured one, also for an angle. Its start and end are not typed but taken from the objects by `measureAll()`.
3. `solveConstraints()` finds the new shape. The unknowns are the ends of lines, the vertices of polylines, centres, radii and the ends of arcs. Newton's method takes the least change of them that makes the equations hold, so one thing may be said twice. Values go to the wanted ones in steps, which keeps the shape from turning into its mirror image.
4. What need not move does not. A fixed point stays; without one, the first point of the first dimension of tied objects does. Radii without a dimension are kept as long as that is possible, bulges of polylines always.
5. A variant is always computed from the drawn block, never from another variant: the same values give the same shape. Values that contradict the constraints are not taken; the insert keeps the ones it had.
6. The solver works before the actions. Actions of a dimension take only objects without constraints, e.g. a hatch or a label; those of other parameters take everything.
7. While a block is edited, `keepTies()` runs after every command, in the same step of undo: what was edited stays where it was put, the rest follows, and dimensions keep their values if they can. A deleted object takes its constraints and dimensions along; so does a polyline that has got other vertices.
8. Commands: GEOMCONSTRAINT, DIMCONSTRAINT, AUTOCONSTRAIN (finds what is met already) and DELCONSTRAINT, and two menus in the bar of the block editor. A dimension that follows from the others is refused.
9. The drawing file has them since schema 43.

## Consequences

- Constraints held only inside blocks until [ADR 0093](0093-constraints-in-drawings.md).
- Arc sides of polylines are joined by their ends only; ellipses, texts, points and nested blocks by their centre or position; splines and hatches not at all. A hatch needs an action of the dimension.
- One constraint cannot be removed alone: DELCONSTRAINT takes all of the selected objects.
- DXF got such a block as a plain one until [ADR 0082](0082-constraints-in-dxf.md). Formulas between dimensions came in [ADR 0081](0081-formulas-of-blocks.md).
