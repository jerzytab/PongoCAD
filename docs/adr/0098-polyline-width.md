# ADR 0098: Width of polylines

## Context
Polylines had no width. A DXF drawing with thick walls or arrows made of polylines came in
as thin lines, and went out without the width, silently.

## Decision
1. A `PolylineVertex` has a start and an end width of the segment that begins there, as in
   DXF. It is a length in the drawing: it grows with SCALE, unlike a lineweight. 0 is a thin
   line. The width kept by the last vertex of an open polyline means nothing.
2. `core/geometry/WidePolyline.hpp` makes outlines to fill. Ends are flat; corners get a
   point when both sides are equally wide and the angle is not too sharp, otherwise they are cut.
   The screen, printing, previews, extents, crossing windows and picking all use it.
3. Snapping, trimming, hatching and lengths work on the middle line. A wide polyline gives way
   to thinner objects under the cursor, like a hatch.
4. Editing keeps the widths: a cut segment has the width it had there, a reversed one swaps
   its ends, joined ones keep their own. OFFSET keeps a width common to all segments; exploding
   drops it, as in AutoCAD.
5. PLINE asks for both widths with Width (W) and remembers the last one. PEDIT and the
   properties set one width for all segments.
6. In DXF a common width is group 43. Otherwise 43 is left out, and vertices have both 40 and
   41 even when one is 0: AutoCAD ignores them when any of this is missing. The widths of a whole
   old POLYLINE are moved to its vertices before libdxfrw reads them.
7. A native file gets schema 51 only when a polyline is wide; older files open as before.

## Consequences
- Not done: changing the width of one existing segment (PEDIT > Edit vertex > Width of
  AutoCAD), FILL off, widths in scripts (they are kept when a script moves the points).
- In a binary R12 DXF a vertex of width 0 takes the width of the whole polyline.
