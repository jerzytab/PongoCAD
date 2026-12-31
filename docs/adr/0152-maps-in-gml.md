# ADR 0152: Maps in GML

## Status

Accepted.

## Context

Polish offices give plots, buildings, plans and topographic maps in GML. It is not one format but a language in which every register has its own schema,
and there are three versions of it. A file holds many kinds of objects, and may have hundreds of megabytes.

## Decision

- GML is read by our own code in `io_geo`, **without schemas**: every element within a member of the collection is an object, its innermost elements are fields,
  and shapes are known by the names that GML gives them. So files of any register and any service are read, not only those we thought of.
- **Each kind of object is a layer**, chosen in the same window as layers of a GeoPackage. Kinds of the Polish land register get plain names. Kinds without a shape, among them persons and
  owners, are not shown.
- The file is not turned into a tree, as with GeoJSON. Entities defined in the file are not expanded, and nothing outside it is opened.
- When an object has several shapes, the one that shows most is taken: an area before a line, and a line before a point.
- Borders that neighbours share by links within the file are followed. An object whose shape has a part that cannot be read is left out and counted, rather than
  shown wrong.
- **The order of coordinates.** By the standard, Polish systems have the north first, but programs often write otherwise than the file says. When the first point lies in
  Poland in one order only, that order is taken. PL-2000 is always settled so; in PL-1992 both may do, and then the name of the system decides: the long forms
  (`urn:`, `http:`) mean the order of the system, and `EPSG:2180` means the east first.

## Consequences

- Maps are not written in GML: that would need a schema for each register.
- Arcs given by a center and angles, Bézier curves and solids are not read.
- A layer has one coordinate system, that of its first object; objects in others are left out.
- Links to other objects are kept as texts.
