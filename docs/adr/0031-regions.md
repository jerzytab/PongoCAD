# ADR 0031: Regions

## Status
Accepted. Partly changed by [ADR 0032](0032-regions-in-editing-and-autocad.md).

## Context
REGION, UNION, SUBTRACT and INTERSECT were in the menu but did not work. The area of a part with holes
could be learned only through a hatch.

## Decision
1. **A `Region` is closed polylines with arcs that do not cross.** The outline runs one way and a hole the
   other, so the area and the centroid come from an ordinary sum. Ellipses and splines are replaced by a
   chain of arcs, as in a hatch.
2. **Operations are computed by `combined()`** on the same graph that finds the area of a hatch. For every
   face of the graph it is known in which sets it lies: crossing an edge changes membership in its set.
   The result is bounded by whatever has a different answer on its two sides. Shared edges and touches
   need no exceptions.
3. **REGION makes a separate region of every closed curve**, also one lying in another (as AutoCAD does);
   a hole is made with SUBTRACT. Open curves join into the areas they close. A region replaces the
   objects it was made of.
4. **UNION, SUBTRACT and INTERSECT also accept closed curves**, without REGION first. The result looks like
   the first object and takes over its identifier, so dimensions and hatches keep following it. An empty
   result changes nothing.
5. **A region has no vertex grips**, only the centroid for moving. EXPLODE turns it into closed polylines.
6. `.pongo` has `schema_version` 16. Older files read without changes.
7. **DXF**: AutoCAD keeps regions in the closed ACIS format, so we write closed polylines with a mark.
   PongoCAD puts a region together from them again.

## Consequences
- In other programs a region from our DXF is ordinary polylines.
- Regions from AutoCAD files are not read.
- A region is not an edge for TRIM and EXTEND, and OFFSET does not work on it.
- The Properties panel gives the area, perimeter and centroid, without moments of inertia.
