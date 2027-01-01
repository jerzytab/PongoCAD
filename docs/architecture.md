# Architecture of PongoCAD

## Layers and the direction of dependencies

```
app
 └─► ui (Qt 6 Widgets)
      ├─► tools (C++23)
      ├─► io_package (.pongopack packages) ─► io_native (Qt 6 Core JSON, the .pongo format)
      ├─► io_patterns (.lin, .pat and .shx files, no Qt)
      ├─► geodesy (PROJ, coordinate systems of maps, no Qt, ADR 0149)
      ├─► io_geo (maps: GeoPackage, SHP, GML, GeoJSON files, what WMS, WMTS and WFS services say, no Qt, ADR 0150-0154)
      ├─► io_pdf (the lines drawn on pages of PDF files, no Qt)
      └─► io_dxf (libdxfrw adapter, ADR 0006)
           └─► core_snap / core_commands
                └─► core_model
                     └─► core_index
                          └─► core_geometry (C++23 STL only)
```

`core_model` (`Document`) owns the spatial index and keeps it up to date with every change of an entity (ADR 0002).

None of the `core_*` modules nor `tools` depends on Qt, which keeps unit tests fast and separates the domain logic from the presentation layer completely.

## Who does what

| Who | What they do | How it reaches the drawing |
| --- | --- | --- |
| The user | draws, types commands, opens and saves files | tools and commands, each a `Command` that can be undone |
| A file or a package | is read by a module of `io` | a new `Document`, or blocks put into the open one |
| A script in Python | runs in a process of its own after consent | messages to `automation`, one undo for the whole script |
| A program in AutoLISP or a macro | runs inside after consent | the same commands that the user has |
| An AI model | answers questions and calls the tools for drawing | a proposal, which the user accepts |
| Git | keeps the history, sends and gets commits | files on the disk, which are then read again |
| Servers of maps and the Marketplace | answer requests | pictures and objects under the drawing, packages in the library |

Formats, programs and services are listed in [interfaces](INTERFACES.md), what they could do wrong in the [assessment of threats](THREATS.md).

## Key principles

1. **World units and screen pixels**:
   - The model keeps coordinates in world units (`double`, the `Y` axis points up).
   - They are converted to screen coordinates (pixels, the `Y` axis points down) only in `ui::Viewport` (tests: `pongocad_ui_tests`).
2. **Changes of state through the `Command` pattern**:
   - A `Document` is modified only by objects that implement the `Command` interface (`execute()` / `undo()`), managed by `UndoStack`.
3. **Comparing floating point numbers**:
   - Using `==` on `double` directly is forbidden; we use `isClose(a, b, eps)` with the constant `kDefaultEps = 1e-9`.
4. **Spatial queries through `Document::queryEntities`**:
   - Snapping, hit tests and window selection take candidates from the index and only then test them exactly. A loop over `entities()` is reserved for operations on the whole drawing (e.g. Select All, drawing).
5. **Performance**:
   - `pongocad_benchmarks` (built together with the tests, run by hand: `pongocad_benchmarks "[!benchmark]"`) measures operations of the core on 50 thousand objects. Measure in a Release build.
6. **Drawing and editing tools in the `tools` module** (ADR 0003):
   - Every interactive command (LINE, MOVE, OFFSET, …) is a `tools::Tool` class. A tool is given points, numbers and keywords, and reaches the outside world through the `tools::ToolHost` interface (the document, the selection, `execute(Command)`, messages of the command line).
   - A tool returns its preview (rubber band, "ghosts" of objects, dimension labels) as data (`ToolPreview`), and `CanvasWidget` only draws it.
   - Typed coordinates (`x,y`, `@dx,dy`, `d<angle`, numbers) are parsed by `tools::parseToolInput`.
   - Names of commands, aliases and suggestions come from one table, `tools::standardCommands()`.
7. **Drawing the canvas** (ADR 0004):
   - The background, the grid, the objects and ordinary grips come from a cached pixmap. It is drawn again only when the revision of the document, of the selection or of the view changes, or the size. Everything that depends on the cursor is drawn every frame as an overlay.
   - Only objects from `Viewport::visibleWorldBounds()` are drawn. Objects use a cosmetic 1 px pen (the fast path of QPainter).
   - After panning the picture is moved and only its new edges are drawn. After a change of objects or of the selection only the part where they are is drawn (`Document::changedArea`, ADR 0123).
   - `pongocad_ui_benchmarks "[!benchmark]"` (a Release build with the GUI) measures the time of a frame with 50 thousand objects, and `"[window]"` the everyday work: opening, saving, drawing, selecting, moving, undo.
8. **Files** (ADR 0006):
   - `.pongo` (compressed JSON, [ADR 0089](adr/0089-compressed-drawings.md)) saves a drawing without losses. DXF is for exchange with AutoCAD.
   - The interface chooses the format by the extension with `ui::loadDrawing` / `ui::saveDrawing` (`DocumentFile.hpp`). The main window knows neither libdxfrw nor JSON. A DWG file is first turned into DXF by the program `pongocad-dwg`, run apart (ADR 0147). It also makes DWG files, which `DwgCopy.hpp` reads back and checks (ADR 0148) and before which it keeps the original (ADR 0155).
   - A loaded document replaces the current one in `MainWindow::replaceDocument`: this clears the undo history, and the canvas forgets the selection and the active tool.
   - "Modified" means that the revision of the document differs from the one of the last save.
9. **Honest interface** (ADR 0007):
   - Controls that start a command are bound by `MainWindow::bindCommand`. A command without a handler is greyed out with a "coming soon" tooltip.
   - Command handlers are registered before the interface is built, and only under names from `tools::standardCommands()`.
10. **Language** (ADR 0067):
   - Texts in the code are in English; `core_text` holds the Polish ones and the current language. Windows ask for them with `tl()`, tools with `msg()`.
11. **Shortcuts** (ADR 0068): key combinations are only in `ui::Shortcuts`; no `setShortcut()` in menus. A new switch gets a `KeyAction` and a handler in `keyHandlers_`.
12. **Annotative objects** (ADR 0072): a view of the model asks `modelAtScale()` for its objects, not `queryEntities()`; tools give new texts, dimensions and inserts `newAnnotation()`.
13. **Dynamic blocks** (ADR 0073–0082): `insert.block` may be a variant with values of its own; to compare it with a block of the document, use `definitionOf()`. A definition also keeps the objects of looks it does not show: ask `hides()` before drawing or measuring one. Parameters can be off in a look: compute with `workingIn()`. Constraints name objects by their ids: `makeBlock()` renumbers both. Remove parameters with `removeParameters()`, so that formulas keep their values.
