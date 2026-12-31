# ADR 0150: Files of maps under the drawing

## Status

Accepted.

## Context

Plots, buildings and roads come as files of maps, most often from QGIS. A designer wants to see them under the drawing, snap to them
and ask for their data, but must not change them by accident. The files may have hundreds of thousands of objects.

## Decision

- SHP (with its DBF, PRJ and CPG) and GeoJSON are read by a small module of our own, `io_geo`, without Qt and without GDAL. It
  has a fuzz program, as the files come from strangers.
- Files of maps are **not objects of the drawing**. The document has a list of layers (name, file, colour, whether it is seen) and a
  project area, both changed by commands. So a layer cannot be selected, moved or erased together with objects, and the
  drawing stays small.
- The objects are read in the background by `MapStore` and moved at once to the coordinate system and the unit of the drawing
  (ADR 0149). After `MAPCONVERT` they are simply read again for the other map.
- The coordinate system comes from the file. When it does not say, the user is asked, and the answer is kept with the layer. The system
  is also recognized when a program names it in its own way: for the Polish ones it is checked that a point has the same coordinates.
- An empty drawing takes the coordinate system of the first map, and metres. One with objects asks, as only its author knows where it lies.
- The project area limits what is read. Objects that reach into it are read whole.
- Maps are drawn under the model, also in viewports, on paper and in PDF. Snapping uses their points and lines, with the
  same switch as the lines of PDF pages.
- The panel "Map" has the layers and what is known about the object pointed at. `MAPTAKE` makes points, polylines and regions of the chosen
  objects, on a layer named as the map and with a data set of its fields (ADR 0144). `MAPFIELDS` makes only the data set.
- The native format keeps the layers since schema 67, with a path relative to the drawing too; DXF in an XRECORD of our own,
  `PONGOCAD_MAPS`. Other programs do not show the maps, but AutoCAD 2027 keeps the list when it saves the file again. A package for sending has the files in it.

## Consequences

- Heights and measures in the files are left out, and so are surfaces in space (multipatch).
- Labels, signs and colours by data stay in QGIS; here a layer has one colour and thin lines.
- A changed file is read again on request, or when the drawing is opened again. ADR 0151 adds a question about it.
- At most 2 GB and 20 million vertices of a file are read. For more, the project area has to be set.
- Python scripts and the AI chat do not see the maps yet.
