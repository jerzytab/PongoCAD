# ADR 0151: Exchange of maps with QGIS

## Status

Accepted.

## Context

Maps under the drawing came from SHP and GeoJSON files (ADR 0150). Today QGIS saves in GeoPackage first of all, users have whole
projects with many layers, and what is drawn here is wanted there too. QGIS itself may not be installed on the computer.

## Decision

- **GeoPackage** is a database of SQLite, which the program has already for PROJ (ADR 0149). It is read by our own code in `io_geo`. Shapes in the
  form of databases (WKB) are read in all their variants; arcs become many short lines. The list of places of objects, when the file has
  one, is used with the project area.
- Such a file is opened only for reading and nothing written in it is trusted. When nobody writes to it, it is opened so that no files
  appear beside it; when QGIS has it open, the newest changes are read too.
- A layer of a map tells the layer in its file (`table`), as one file has many.
- **Projects of QGIS** (`.qgz`, `.qgs`) are read once, when they are added: files of layers, their order, names, coordinate systems, colours and
  what is hidden. What cannot be read, such as services and images, is told. A project is not kept as a link and is never written.
- **`MAPEXPORT`** writes the selected objects, or all that are seen in the model. A layer of the drawing becomes a layer of the map, or several when it has
  points, lines and areas, as a layer of a map has one kind. Closed lines are areas. Texts and blocks are points with fields for what they show.
- GeoPackage and SHP are written in the coordinate system of the drawing, in metres. GeoJSON is written in degrees, as its standard says.
- Files are made in memory and put in their places whole. A GeoPackage that another program has open is not replaced.
- When the user comes back to the program, it looks whether files of maps have changed and **asks** whether to read them again. A GeoPackage is touched
  even by opening it, so its own dates of changes are compared.

## Consequences

- An export replaces the whole file; adding layers to an existing GeoPackage is not possible yet.
- Filters of layers, labels and signs of a project are left out: a layer has one colour, that of its first sign.
- SHP cuts names of fields to 10 bytes and texts to 254.
- A program that changes a GeoPackage without telling the date is not noticed; the file can be read again by hand.
- Curves are written as lines that stay within a millimetre of them.
