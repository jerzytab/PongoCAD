# ADR 0037: Measuring, LIST, DIVIDE and MEASURE

- Status: accepted
- Date: 2026-12-22

## Decision

1. DIST, AREA, MEASURERADIUS, MEASUREANGLE, ID and LIST change nothing in the drawing. The result goes to the
   command window, in the units of UNITS. LIST also shows it in a separate window, because it does not fit in
   the command window.
2. Lengths and areas are computed by `core/model/Measure`. A curve is turned into a chain of segments and arcs
   with the accuracy `Fine` (an ellipse and a spline differ from it by less than 1e-7 of their size), and the
   division points go back onto the curve.
3. The rules of division are those of AutoCAD 2027 and were checked with it on numbers: a closed curve also gets
   a point where it starts; MEASURE counts from the end closer to the click and puts a point at the other end
   when it comes out even; a circle and an ellipse are always counted from the start; a block turns with the
   run of the curve.
4. AREA takes corners, an object or a point inside an area (like BOUNDARY) and can add and subtract. An open
   curve is closed with a segment that is not counted in the length. Unlike in AutoCAD it also works on an arc.

## Consequences

- The menu item Insert → Field (a text field) is now FIELD (WSTAWPOLE in Polish) and still does not work,
  because POLE in the Polish AutoCAD measures an area.
- MEASUREGEOM runs the same tools one after another, until the Exit option. It starts with Quick, like AutoCAD:
  horizontal and vertical distances between the nearest lines, lengths of these lines, radii and angles between
  them (`QuickMeasureTool`, drawn by `MeasurePainter`). The area does not have to be closed. A click in a
  closed area gives its area and perimeter. There are no Volume and Mode options.
- Points of a division do not follow the object, as in AutoCAD.
