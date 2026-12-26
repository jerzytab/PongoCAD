# ADR 0032: Regions in editing and in AutoCAD files

## Status
Accepted. Changes points 6 and 7 and the consequences of [ADR 0031](0031-regions.md).

## Context
The first version of regions did not read regions from AutoCAD, and wrote its own to DXF as polylines.
They could not be used for trimming or be offset either, and in SUBTRACT the objects to subtract were
picked one by one.

## Decision
1. **DXF contains a real REGION.** AutoCAD keeps it as an ACIS boundary model. We read the text form (SAT,
   DXF 2000-2010) and the binary one (SAB, since 2013), and write SAT 7.0. The meaning of a pointer is
   recognised by the type of the record it points to, so fields added in other versions do no harm.
2. **The reference is files from AutoCAD 2027** (`tests/io/dxf/data`) with the areas and perimeters it gives
   itself. Writing was checked by opening our files in AutoCAD.
3. **Ellipses and splines in a region** are replaced by arcs at most one ten-millionth of their size away
   from the curve. Hatches keep coarser ones. The ends of such arcs are not snap points.
4. **`Region::offset()`** adds or subtracts the strips swept by the edges. Corners of lines stay sharp,
   others are rounded. Parts may join, fall apart or disappear.
5. **A second selection**: a tool that returns `wantsMoreObjects()` after `start()` gets another set,
   selected like the first one, also with a window.
6. **`.pongo` has the lowest version that holds the drawing** (from 14): 15 only with a gradient, 16 with a
   region.
7. **A DXF is made next to the old file and only then replaces it.** `copy_file()` of the library shipped
   with Qt cannot overwrite, so saving again failed.

## Consequences
- Programs that do not know REGION skip it; they saw polylines before.
- We skip regions not parallel to the XY plane and those with curves stored by reference. The import
  report counts them.
- A region can be offset and used for trimming, but cannot be trimmed itself: it must be closed.
- An older version of the program still cannot open a drawing with a region.
