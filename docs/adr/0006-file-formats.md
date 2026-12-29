# ADR 0006: File formats: native JSON, and DXF through libdxfrw

- **Status**: Accepted
- **Date**: 2026-12-21

## Context

PongoCAD must save drawings without losses and exchange them with AutoCAD. AutoCAD reads and writes DXF. DWG is a closed format.

## Decision

1. **The native `.pongo` format** is JSON (`io_native`, Qt Core):
   - Fields: `format: "pongocad-drawing"` and `schema_version` (9 at the time, see ADR 0010–0017). A file with a newer version is refused with a message instead of being read in part.
   - We save layers with identifiers, objects, the active layer and the colour. `double` numbers pass without losses.
   - Saving is atomic (`QSaveFile`): an interrupted save does not destroy the previous version of the file.
   - Loading errors are in the language of the program and give the path in the JSON (e.g. `entities[3].radius`).
2. **DXF** goes through libdxfrw (GPL-2.0-or-later, the LibreCAD project) and is hidden behind `IDxfReader` / `IDxfWriter` (`io_dxf`). The library is added by `FetchContent` at a pinned commit (tag LC2.2.0). We build it as a separate target `pongocad_libdxfrw` with warnings off, because its own CMakeLists requires CMake < 4 and turns on `-Werror`.
   - We write DXF of AutoCAD 2007 (AC1021, ASCII). The text is in UTF-8, so Polish names of layers pass.
   - Colours: if a colour is in the ACI palette, we write its ACI index. Otherwise we write the true color (code 420) and the nearest ACI.
   - The import covers LINE, CIRCLE, ARC, LWPOLYLINE and 2D POLYLINE, with bulges. Other types are counted in the import report (`ImportReport::skippedByType`) and shown by the interface.
   - A drawing from which something was skipped is not bound to the source file. The first "Save" asks for a new name, so as not to erase from the original the objects that PongoCAD does not understand yet.
   - libdxfrw opens files by `const char*`, which on Windows breaks paths with Polish letters. So the adapter copies the file to a temporary one with an ASCII name and works on that.
3. **Autosave** every 5 minutes, only when there are unsaved changes, to `AppLocalData/autosave/autosave.pongo`. The copy is removed after saving and after a normal exit. If it is there at the start, PongoCAD offers to recover it.

## Consequences

- License: libdxfrw is GPL-2.0-or-later, so distributing PongoCAD with it falls under the GPL. Release 1.0 (stage 9) must contain the text of the license and the source code.
- DWG is not supported (libdxfrw reads only some versions of DWG). The user converts DWG → DXF in another program.
- Ellipses, splines, texts, blocks and dimensions are skipped by the import for now. They come in stages 7–8.
