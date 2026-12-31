# ADR 0149: Coordinate systems of maps

## Status

Accepted.

## Context

Working with maps, and with QGIS, needs to know in which coordinate system a drawing lies, and a way to move it to another one.
In Poland surveys are in PL-2000 (four zones), maps of the whole country in PL-1992, and old ones in the zones of PL-1965.
Own formulas would be enough for the first two, but not for the change of datum of the older ones, nor for maps of other countries.

## Decision

- A new module, `geodesy`, wraps **PROJ**. No other module sees it. PROJ is built from pinned sources with **SQLite**, which holds
  its list of systems. The list (`proj.db`) is a part of the program, so there is no file to lose. PROJ is built without its
  network functions and without grid files.
- The drawing has at most one `CoordinateSystem`: an EPSG code and a name. The model has the coordinates of the map, with X to the
  east and Y to the north, in units of the drawing. `MAPSYSTEM` tells the system and the unit, and moves nothing.
- `MAPCONVERT` moves the model. Vertices of lines, polylines, splines and hatches go exactly to their places. Bulges of polylines
  are kept, and an arc goes through its three points. Circles, ellipses, blocks and images are moved, turned and scaled as the map is
  in their middle. Texts and tables are moved and turned, but keep their height. Definitions of blocks do not change.
- Views of the model, coordinate systems of the user (UCS) and viewports on sheets follow. Constraints are removed, as they hold
  lengths and directions of the old map, and the user is told so.
- When one point has no place on the other map, nothing is changed. Ways that would skip the difference between datums are not
  used at all, as they are wrong by about a hundred metres. The accuracy of the way is told when it is 1 cm or worse.
- The window warns when the objects lie outside the area of the chosen system. This shows a wrong unit, a wrong zone, and X and Y
  the other way round.
- The native format keeps the system since schema 66; DXF in an XRECORD of our own, `PONGOCAD_COORDINATE_SYSTEM`. Other programs
  leave it aside, and AutoCAD 2027 keeps it when it saves the file again.

## Consequences

- Points of three towns were worked out apart from PROJ, with the series of Krüger; both agree to a millimetre between PL-2000 and PL-1992.
- Straight lines stay straight, though on the other map a long one would be slightly bent. Between PL-2000 and PL-1992 it does not matter for lines of a
  building plot; lines many kilometres long can be divided first.
- Without grid files the conversion of old systems, such as PL-1965, has the accuracy of the published parameters, about a metre.
- `GEODATA` of AutoCAD is neither read nor written.
- Names of systems and countries are in English, as in the EPSG list.
- Building the program takes a few minutes longer the first time.
