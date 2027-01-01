# ADR 0157: Objects of the drawing in AutoLISP

## Status

Accepted. Continues [ADR 0156](0156-autolisp.md).

## Context

Most programs of offices read objects by `entget`, choose them by `ssget` with a filter and change them by `entmod`. They know objects
as lists of pairs in the codes of DXF, and expect these lists to look as AutoCAD writes them.

## Decision

- `lisp::Drawing` is what the interpreter needs of the drawing. `LispDrawing` in `src/ui` does it, on the thread of the window, because
  selecting needs the canvas. One call is one piece of work, so that a filter over the whole drawing is not a call for each object.
- Records are made straight from the objects and not by writing a DXF file: a program reads one object at a time, thousands of times.
- Kinds with full records: LINE, CIRCLE, ARC, LWPOLYLINE, POINT, TEXT, MTEXT, ATTDEF, INSERT, ELLIPSE, SPLINE, HATCH, XLINE, RAY, and
  linear and aligned dimensions. Other kinds give their name, layer and looks, and `entmod` changes only these.
- `entmake` makes the same kinds, and also SOLID (as a hatch), POLYLINE with VERTEX, blocks, inserts with attributes, and layers.
- `entmod` gives `nil` when the record is wrong, as in AutoCAD. When PongoCAD does not have what the record asks for, the program ends
  with a message, so that nothing is lost in silence.
- Every change goes through a command of the undo stack, and all changes of one run are one step to undo.
- `vlax-curve-...` works on the names of objects, without `vlax-ename->vla-object` doing anything. The parameter of a curve runs as in
  AutoCAD: by segments on a polyline, by angle on arcs and ellipses. Programs for lengths and stations use little else of Visual LISP.
- Names of layers are found without regard to capitals.

## Consequences

- No extended data (`-3`), dictionaries, `xrecord` or `entmakex` of other tables. A filter with `-3` finds nothing.
- Objects inside blocks can be read, but not changed. Of an attribute only the value can be changed.
- Arcs and circles that a hatch has as edges are given as polylines.
- Each change follows what is tied to the object (dimensions, hatches), which takes time that grows with the drawing.
