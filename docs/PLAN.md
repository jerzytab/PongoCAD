# Project plan: PongoCAD

A desktop 2D CAD editor in C++23 and Qt 6 with DXF support.
Specification, architecture and roadmap (version 1.0 of the plan).

| Parameter | Decision |
|---|---|
| Platform | Desktop: Windows, Linux |
| Programming language | C++23 |
| GUI | Qt 6 Widgets |
| Build | CMake + vcpkg |
| DXF | libdxfrw (through an adapter) |
| DWG | LibreDWG, in the program `pongocad-dwg` (a separate process) |
| License | GPL-3.0-or-later |
| Character | Personal project (learning and portfolio) |
| Name | PongoCAD |

## 1. Goal and principles
- **Goal**: a desktop program for 2D technical drawing, inspired by the way of working in AutoCAD: drawing and editing objects, layers, precise picking of points (snaps), a command line, and import and export of DXF.
- **Guiding principles**:
  1. Precision of geometry matters more than looks.
  2. The core (model, geometry, commands) is independent of Qt and testable.
  3. Every change of a document goes through a `Command` object, which gives undo/redo.
  4. After every stage the program works and has tests.
  5. The internal format is richer than DXF; DXF is only for exchanging data.

## 2. Scope of the MVP (Level A)
| Area | Features |
|---|---|
| Drawing | Line, Polyline (with arcs), Circle, Arc, Rectangle |
| Editing | Erase, Move, Copy, Rotate, Scale, Mirror |
| Selection | Click, window, crossing, grips |
| Precision | Snaps: endpoint, midpoint, center, intersection; Ortho; grid; typed coordinates (`x,y`, `@dx,dy`, `@dist<angle`) |
| View | Pan, zoom to the cursor, Zoom Extents, grid |
| Layers | Name, colour, visibility, lock; ByLayer colour |
| Interface | Canvas, command line with aliases (L, C, M, CO, RO), layer panel, status bar, AutoCAD style + the guidelines of the university (`acad.cuix`) |
| Files | Native format (JSON), import and export of DXF (`LINE`, `CIRCLE`, `ARC`, `LWPOLYLINE`, layers) |
| History | Undo/Redo |

## 3. Architecture of modules (CMake)
- `core_geometry` — `Vec2`, `Angle`, `Line`, `Circle`, `Arc`, intersections, distances, tolerances (STL only)
- `core_model` — `Document`, `Layer`, entities, identifiers (`core_geometry`)
- `core_commands` — `Command`, `UndoStack`, editing commands (`core_model`)
- `core_index` — Spatial grid: hit test, window queries (`core_model`)
- `core_snap` — Snap engine, Ortho (`core_model`, `core_index`)
- `io_native` — Writing and reading JSON with a `schema_version` (`core_model`, Qt Core)
- `io_package` — `.pongopack` packages of symbols and scripts, and the folder of installed ones (`io_native`, `core_commands`)
- `io_dxf` — Adapter to `libdxfrw` (`core_model`, `libdxfrw`)
- `tools` — Interactive tools as state machines (`core_*`)
- `ui` — Canvas, panels, toolbars, command line, main window (`Qt Widgets`, `tools`)
- `app` — `main()`, settings, shortcuts (everything)

## 4. Roadmap

### Versions
| Version | Name | In one sentence |
|---|---|---|
| 0.1 | Prototypus | The first public version, released on 2026-12-29 |
| 0.2 | Aquaeductus | Connects PongoCAD with other programs and data, as an aqueduct does, and makes everyday drawing quicker |
| 0.3 | Lingua | Speaks other languages |
| 0.4 | Inserere | Is made of modules, and grows by those that users make and add |
| 1.0 | Universalis | The official version |

**0.2 Aquaeductus**, in this order
- Repairs of what users report, all the time.
- Trimming by dragging across the parts to remove. Done.
- One search field (Ctrl+Shift+K, as Ctrl+K opens hyperlinks) for commands, layers, settings and drawings. Done.
- Health of the drawing: `AUDIT` also finds gaps in outlines, objects that partly cover each other and lines that could be joined, and repairs them one by one or all at once. Done.
- Comparing two drawings: what was added, removed and changed, in colours and on a list. Each change can be taken over or left. Done.
  - Then older versions from git, when the drawing is in a repository: chosen from the list of commits, only read. Done.
  - Then a simple history for those without git: versions saved with a description, in a file beside the drawing. Done.
  - Both in one panel, with what each version changed. Done.
  - Changes since the last commit and commits, in a panel too, with sending them to a server. Done.
- Own data of objects, such as the number and the owner of a plot. GIS needs them, and tables can use them.
  - Sets of fields, filling them in for many objects at once, saving in both formats. Done.
  - Numbers and dates compared in filters, fields in texts, tables of the data. Done.
- PDF as an underlay.
  - A page under the drawing: fitting, clipping, fading, printing, saving in both formats. Done.
  - Snapping to the lines of the page. Done.
- DWG files: opening, attaching, inserting and saving. Done.
- GIS, working together with QGIS through open formats. A layer of a map lies under the drawing, as an underlay: it can be seen, snapped to and
  asked for its data, but not changed by accident. Taking over makes plain objects with own data of the chosen ones.
  - The coordinate system of the drawing, chosen from a list with the Polish ones on top, and converting the drawing to another one (PROJ). Done.
  - The panel "Map": SHP and GeoJSON, the project area that limits what is read, zooming, identifying objects, taking over, fields from a file. Done.
  - GeoPackage, which is the main format for exchange with QGIS, projects of QGIS, and exporting from PongoCAD. Done.
  - GML, Polish data of plots and buildings first. Done.
  - Maps from the internet: WMS, WMTS and tiles as of OpenStreetMap. Nothing is connected before the user allows a server, and nothing
    is downloaded in advance. Done.
  - Objects from the internet: WFS, and finding a plot by its number (ULDK). The same applies to them. Done.
  - Left out: GDAL, which reads nearly everything but is large; editing data on a server; services of ArcGIS.
- Mouse gestures: the right button held and moved to one of eight sides starts a command. Done.
- Commands suggested beside the selected objects. Done.
- Repeated shapes turned into blocks. Done.
- Notes pinned to objects, with a state, a photo and a report in PDF. Done.
- Work without a window: converting files and printing to PDF from a terminal. Done.
- Quicker drawing of detailed blocks and dense polylines seen from afar. Done.
- Quicker maps from the internet: tiles shown as they come, and only the missing strip of a photo asked for. Done.
- Nothing lost or stuck without a word: DWG files converted in the background with a button to cancel, automatic copies of scripts, warnings about data that DXF cuts and about files too large for servers of git. Done.
- Own automation, beside the scripts in Python that there already are:
  - AutoLISP: running `.lsp` files made for AutoCAD, as far as they use what a 2D drawing has. Done.
  - Macros: a series of commands under one name. Done.
  - An editor of scripts in the program. Done.

**0.3 Lingua**
- More languages of the program, its commands and its help.
- Languages as packages in the Marketplace, so that anybody can make one.

**0.4 Inserere**
- An architecture of modules. It is designed at the beginning of 0.4, as much of the program may have to change for it. It concerns the
  whole program, not only additions of users. Open questions:
  - Which parts of PongoCAD itself become modules that can be left out or added later, so that the program takes less room?
  - Python only, or C++ too?
  - What may a module add: panels, buttons, commands, kinds of objects?
  - How is the user protected from a harmful one?
  - How does it keep working when the program changes?
- Own tools with their own panels and toolbars.
- Running scripts from a terminal, without a window.
- The first modules, which show that the architecture works. They are still to be chosen.

**1.0 Universalis**
- No new large features: everything above polished, stable and described.
- Promises: drawings and modules made for 1.0 will work in later 1.x versions.
- A DOI from Zenodo.

**Not planned:** 3D, BIM and point clouds; several people in one drawing at once, which needs a server and accounts; drawings made or corrected automatically from marked PDF files; commands by voice.

### Stages
- **Stage 0. Skeleton** — Repository, CMake + presets, vcpkg, clang-format/tidy, Catch2, CI, an empty Qt window
- **Stage 1. Geometry** — `Vec2`, `Angle`, `EPS`/`isClose`, `Line`, `Circle`, `Arc`, distances, intersections
- **Stage 2. View** — Own canvas widget, world↔screen transformations, pan, zoom to the cursor, grid, coordinates in the status bar
- **Stage 3. Model and drawing** — `Document`, entities, `Layer`, `Command`, `UndoStack`, observers, drawing tools, command line
- **Stage 4. Selection and editing** — Hit test, window and crossing, grips; Erase, Move, Copy, Rotate, Scale, Mirror
- **Stage 5. DXF import** — Integration of `libdxfrw`, `IDxfReader`, adapter, import report, Zoom Extents
- **Stage 6. Snaps and precision** — Endpoint, midpoint, center, intersection, Ortho, typed coordinates
- **Stage 7. Layers** — Layer panel, ByLayer colour, visibility, lock
- **Stage 8. Saving and export** — JSON with a `schema_version`, `IDxfWriter` and DXF export
- **Stage 9. ZIP package and licenses** — done, version 0.1.0 ([ADR 0018](adr/0018-release-packages.md)). The installer followed ([ADR 0128](adr/0128-installer.md)); version 1.0 only after the missing features are added
- **Stage 10. Adding features** — done so far:
  - clipboard, ARRAY, STRETCH, MATCHPROP ([ADR 0019](adr/0019-clipboard-and-changes.md))
  - editing, renaming and deleting blocks ([ADR 0020](adr/0020-block-editor.md))
  - block attributes ([ADR 0021](adr/0021-block-attributes.md))
  - leaders ([ADR 0022](adr/0022-leaders.md))
  - tables with formulas and styles ([ADR 0023](adr/0023-tables.md), [ADR 0024](adr/0024-table-formulas-and-styles.md))
  - splines and ellipses in editing commands ([ADR 0025](adr/0025-curves-in-editing.md))
  - associative dimensions and hatches ([ADR 0026](adr/0026-associative-annotation.md))
  - reading MULTILEADER ([ADR 0027](adr/0027-multileaders.md))
  - renaming and deleting styles ([ADR 0028](adr/0028-style-names.md))
  - revision cloud and CHAMFER for arcs ([ADR 0029](adr/0029-revision-cloud-and-arc-chamfer.md))
  - gradient fill ([ADR 0030](adr/0030-gradients.md))
  - regions ([ADR 0031](adr/0031-regions.md), [ADR 0032](adr/0032-regions-in-editing-and-autocad.md))
  - offset of polylines with arcs ([ADR 0033](adr/0033-polyline-offset.md))
  - construction lines XLINE and RAY ([ADR 0034](adr/0034-construction-lines.md))
  - BOUNDARY ([ADR 0035](adr/0035-boundary.md))
  - drawing units UNITS ([ADR 0036](adr/0036-units.md))
  - measuring with DIST, AREA, LIST, and DIVIDE and MEASURE ([ADR 0037](adr/0037-measuring.md))
  - draw order ([ADR 0038](adr/0038-draw-order.md))
  - quick layer commands ([ADR 0039](adr/0039-layer-commands.md))
  - layers frozen in a viewport ([ADR 0040](adr/0040-layers-frozen-in-views.md))
  - merging, deleting and walking through layers ([ADR 0041](adr/0041-whole-layer-commands.md))
  - layer states and fading of locked layers ([ADR 0042](adr/0042-layer-states.md))
  - layers that are not plotted ([ADR 0043](adr/0043-printed-layers.md))
  - snapping and dimensioning through viewports ([ADR 0044](adr/0044-snapping-and-measuring-through-views.md))
  - Parallel and Apparent Intersection snaps ([ADR 0045](adr/0045-parallel-and-apparent-intersection.md))
  - editing MTEXT on the drawing with formatting ([ADR 0046](adr/0046-text-editor.md))
  - paragraphs, lists and fractions in text ([ADR 0047](adr/0047-paragraphs-lists-fractions.md))
  - command line with clickable options ([ADR 0048](adr/0048-command-line.md))
  - typing lengths and angles on the drawing ([ADR 0049](adr/0049-typed-length-and-angle.md))
  - several drawings in tabs ([ADR 0050](adr/0050-drawing-tabs.md))
  - Python scripts: dropping them on the window, own commands and questions ([ADR 0051](adr/0051-python-automation.md))
  - symbol packages and the Library panel ([ADR 0052](adr/0052-packages.md))
  - the "Block Definition" window ([ADR 0053](adr/0053-block-definition-window.md))
  - package of BDOT500 point signs ([ADR 0054](adr/0054-bdot500-point-signs.md))
  - the Marketplace window ([ADR 0055](adr/0055-marketplace.md))
  - texts and symbols in linetypes, and BDOT500 line and area signs ([ADR 0056](adr/0056-marks-in-linetypes.md))
  - own label in a line ([ADR 0057](adr/0057-own-text-in-line.md))
  - slopes, banks and dikes ([ADR 0058](adr/0058-slopes-between-edges.md))
  - gate, wicket and shelter ([ADR 0059](adr/0059-gates-and-shelters.md))
  - wide pipes drawn by their edges ([ADR 0060](adr/0060-wide-pipes.md))
  - slope strokes that follow the edges ([ADR 0061](adr/0061-slopes-that-follow.md))
  - external references, stage 1 ([ADR 0062](adr/0062-external-references.md))
  - clipping of underlays and references in DXF ([ADR 0063](adr/0063-clipped-references.md))
  - project properties and background colour ([ADR 0064](adr/0064-project-settings.md))
  - images as underlays ([ADR 0065](adr/0065-images-as-underlays.md))
  - the settings tab ([ADR 0066](adr/0066-settings-tab.md))
  - language of the program and of commands ([ADR 0067](adr/0067-language.md))
  - keyboard shortcuts and their changes ([ADR 0068](adr/0068-keyboard-shortcuts.md))
  - dragging layout tabs to another place ([ADR 0017](adr/0017-layouts.md))
  - linetypes and hatch patterns from `.lin` and `.pat` files ([ADR 0069](adr/0069-lin-and-pat-files.md))
  - colour, linetype and lineweight of layers in single viewports ([ADR 0070](adr/0070-layers-in-viewports.md))
  - the calculator ([ADR 0071](adr/0071-calculator.md))
  - annotative texts, dimensions, leaders and blocks ([ADR 0072](adr/0072-annotative-objects.md))
  - lengths of blocks that every insert can have of its own ([ADR 0073](adr/0073-lengths-of-blocks.md))
  - parts of blocks that turn, are mirrored, move and are repeated, and lists of sizes ([ADR 0074](adr/0074-parameters-of-blocks.md))
  - several looks in one block, chosen for every insert ([ADR 0075](adr/0075-looks-of-blocks.md)), with parameters turned off in some of them ([ADR 0076](adr/0076-parameters-off-in-looks.md))
  - objects that grow with a length and blocks that turn to the line they are put on ([ADR 0077](adr/0077-scaling-and-alignment-of-blocks.md))
  - a width and a height, or a length and an angle, with one grip ([ADR 0078](adr/0078-two-values-with-one-grip.md))
  - tables whose rows set lengths, angles, sides and looks, with descriptions ([ADR 0079](adr/0079-tables-of-blocks.md))
  - constraints and dimensions that shape the objects of a block ([ADR 0080](adr/0080-constraints-in-blocks.md)), with formulas and variables ([ADR 0081](adr/0081-formulas-of-blocks.md)), exchanged with AutoCAD through DXF ([ADR 0082](adr/0082-constraints-in-dxf.md))
  - the AI chat, stage 1: asking Claude beside the drawing ([ADR 0083](adr/0083-ai-chat.md)); with Gemini, OpenAI and Ollama to choose from ([ADR 0084](adr/0084-chat-providers.md)); stage 2: drawing what the user asks for, as a proposal to take or discard ([ADR 0085](adr/0085-drawing-from-the-chat.md)); stage 3: drawing from photos and sketches with dimensions ([ADR 0086](adr/0086-pictures-in-the-chat.md)); stage 4: the cost of answers and own instructions ([ADR 0087](adr/0087-cost-and-own-instructions-in-the-chat.md)); fewer tokens for the same drawing ([ADR 0088](adr/0088-fewer-tokens-in-the-chat.md))
  - compressed `.pongo` files; older ones still open ([ADR 0089](adr/0089-compressed-drawings.md))
  - the user coordinate system, stage 1 ([ADR 0090](adr/0090-user-coordinate-system.md))
  - fields: texts and cells of tables that update themselves ([ADR 0091](adr/0091-fields.md))
  - help about commands under F1 ([ADR 0092](adr/0092-help.md))
  - constraints between objects of a drawing, geometric ones, dimensions with formulas and variables, copying and trimming, DXF ([ADR 0093](adr/0093-constraints-in-drawings.md))
  - own title bar with quick tools and the search ([ADR 0094](adr/0094-own-title-bar.md))
  - the application menu with options of every row, import of objects, a copy in DXF, all layouts in one PDF ([ADR 0095](adr/0095-application-menu.md))
  - purging unused blocks, layers, linetypes and styles ([ADR 0096](adr/0096-purge.md))
  - snapping to one kind of points for one point only: a short name (END, MID...) or Shift + right button;
    a line may begin tangent or perpendicular to a curve, the place being found from its other end
  - circles from the diameter, through two or three points, and tangent to two or three objects;
    arcs from the start, the end, the center, the angle, the chord, the direction and the radius
  - LENGTHEN: changing the length of lines, arcs, open polylines and curves by a value, in percent, to a total or by dragging
  - PEDIT: closing, joining, vertices, arcs through the vertices and the direction of polylines ([ADR 0097](adr/0097-polyline-editing.md))
  - width of polylines, also different at both ends of a segment, on the screen, on paper and in DXF ([ADR 0098](adr/0098-polyline-width.md))
  - the File menu without entries that do nothing, ETRANSMIT: a .zip with the drawing and its files,
    AUDIT: finding empty objects, doubles and missing files ([ADR 0099](adr/0099-file-menu.md))
  - the Edit menu without entries that do nothing, FIND: finding and replacing texts everywhere ([ADR 0100](adr/0100-find-and-replace.md))
  - the View menu without 3D, ZOOM with a window and the previous view, PAN, named views and several viewports at once ([ADR 0101](adr/0101-view-menu.md))
  - the Insert menu without 3D and old formats, layouts from other drawings and hyperlinks ([ADR 0102](adr/0102-insert-menu.md))
  - the Format menu without dead entries, leader styles, the look of points, own scales and RENAME ([ADR 0103](adr/0103-format-menu.md))
  - the Tools menu without dead entries, lists of blocks, lengths and areas ([ADR 0104](adr/0104-data-extraction.md))
  - rings, wipeouts and the Draw menu without 3D ([ADR 0105](adr/0105-donuts-and-wipeouts.md))
  - dimensions of arc lengths, coordinates and far centres, many at once, and marks of centres ([ADR 0106](adr/0106-special-dimensions.md))
  - changing dimensions already drawn: spacing, breaks, places of texts, slanted lines, style and objects followed ([ADR 0107](adr/0107-editing-dimensions.md))
  - the Modify menu laid out as in AutoCAD, with editing of splines, hatches, images, attributes and texts, binding of references and moving objects between a sheet and the model ([ADR 0108](adr/0108-modify-menu.md))
  - frames, transparency and quality of images, leaders with many arrows and viewports of any shape ([ADR 0109](adr/0109-frames-arrows-and-viewport-shapes.md))
  - multilines with their styles, joints and gaps ([ADR 0110](adr/0110-multilines.md))
  - two drawings at once, tidied Window and Help menus ([ADR 0111](adr/0111-two-drawings-at-once.md))
  - blending curves, printing and deleting selected layouts ([ADR 0112](adr/0112-blend-and-selected-layouts.md))
  - PEDIT of many polylines, joining over gaps, splines, the width of one segment ([ADR 0113](adr/0113-many-polylines.md))
  - Tab fields for circles, polygons, rotation and grips ([ADR 0114](adr/0114-more-point-fields.md))
  - centre marks, gaps in dimensions and viewports that follow objects ([ADR 0115](adr/0115-more-that-follows.md))
  - trimming, extending and offsetting multilines ([ADR 0116](adr/0116-editing-multilines.md))
  - linked files and fonts in packages ([ADR 0117](adr/0117-linked-files-and-fonts-in-packages.md))
  - the model in several parts of the screen ([ADR 0118](adr/0118-model-in-several-parts.md))
  - groups of objects, `ALIGN` and `WBLOCK` ([ADR 0119](adr/0119-groups.md))
  - hidden objects, `FS`, `TEXTALIGN` and `SOLID` ([ADR 0120](adr/0120-objects-in-sight.md))
  - `FILTER` with named filters ([ADR 0121](adr/0121-object-filters.md))
  - quick properties beside the selected objects ([ADR 0122](adr/0122-quick-properties.md))
  - drawing only what changed, measured with 50 thousand objects ([ADR 0123](adr/0123-drawing-only-what-changed.md))
  - named groups and their list ([ADR 0124](adr/0124-named-groups.md))
  - lasso, pinned drawings and a light theme ([ADR 0125](adr/0125-lasso-pins-and-themes.md))
  - side panels as tabs in one place ([ADR 0126](adr/0126-panels-in-one-place.md))
  - arrangement of the window remembered between sessions ([ADR 0127](adr/0127-remembered-arrangement.md))
  - the installer and one file that makes a release ([ADR 0128](adr/0128-installer.md))
  - the package for Fedora ([ADR 0129](adr/0129-linux-package.md))
  - the name PongoCAD instead of MicroCAD ([ADR 0130](adr/0130-pongocad.md))
  - the package for Debian and Ubuntu ([ADR 0131](adr/0131-debian-package.md))
  - the package for Arch Linux ([ADR 0132](adr/0132-arch-package.md))
  - the AppImage ([ADR 0133](adr/0133-appimage.md))
  - automatic checks on GitHub ([ADR 0134](adr/0134-checks-on-github.md))
  - damaged files fed to the readers at random ([ADR 0135](adr/0135-fuzzing.md))
  - trimming and extending by dragging across objects ([ADR 0136](adr/0136-trimming-by-dragging.md))
  - one search field for the whole program ([ADR 0137](adr/0137-search-everywhere.md))
  - gaps, overlaps and lines to join in `AUDIT` ([ADR 0138](adr/0138-health-of-the-drawing.md))
  - comparing two drawings ([ADR 0139](adr/0139-comparing-drawings.md))
  - versions of a drawing from git ([ADR 0140](adr/0140-versions-from-git.md))
  - versions saved with a description ([ADR 0141](adr/0141-history-of-a-drawing.md))
  - a panel for the history of a drawing ([ADR 0142](adr/0142-history-panel.md))
  - commits from the program ([ADR 0143](adr/0143-commit-panel.md))
  - own data of objects ([ADR 0144](adr/0144-own-data-of-objects.md))
  - pages of PDF files under the drawing ([ADR 0145](adr/0145-pdf-underlays.md))
  - snapping to the lines of PDF pages ([ADR 0146](adr/0146-snapping-to-lines-of-pdf-pages.md))
  - opening DWG files ([ADR 0147](adr/0147-opening-dwg-files.md))
  - saving copies as DWG ([ADR 0148](adr/0148-saving-copies-as-dwg.md))
  - coordinate systems of maps ([ADR 0149](adr/0149-coordinate-systems-of-maps.md))
  - files of maps under the drawing ([ADR 0150](adr/0150-files-of-maps-under-the-drawing.md))
  - exchange of maps with QGIS ([ADR 0151](adr/0151-exchange-of-maps-with-qgis.md))
  - maps in GML ([ADR 0152](adr/0152-maps-in-gml.md))
  - maps from the internet ([ADR 0153](adr/0153-maps-from-the-internet.md))
  - objects of maps from the internet ([ADR 0154](adr/0154-objects-of-maps-from-the-internet.md))
  - saving an opened DWG in its own file ([ADR 0155](adr/0155-saving-an-opened-dwg.md))
  - AutoLISP ([ADR 0156](adr/0156-autolisp.md))
  - objects of the drawing in AutoLISP ([ADR 0157](adr/0157-objects-in-autolisp.md))
  - the script editor ([ADR 0158](adr/0158-script-editor.md)) with a terminal ([ADR 0160](adr/0160-terminal-under-the-scripts.md))
  - macros ([ADR 0159](adr/0159-macros.md))
  - the history of the whole repository ([ADR 0161](adr/0161-history-of-the-repository.md))
  - branches, rolling back and differences in a tab ([ADR 0162](adr/0162-branches-and-differences-in-a-tab.md))
  - merging two versions of a drawing or a script, without windows so far ([ADR 0163](adr/0163-merging-drawings-and-scripts.md))
  - merging branches, with questions where they clash ([ADR 0164](adr/0164-merging-branches-in-a-tab.md))
  - getting commits from the server and merging them ([ADR 0165](adr/0165-getting-commits-from-the-server.md))
  - cloning, and merging repositories that began separately ([ADR 0166](adr/0166-cloning-and-separate-beginnings.md))
  - commits signed off by their authors, and releases with a signed list of sums
    ([ADR 0167](adr/0167-signed-off-commits-and-signed-releases.md))
  - commands started by gestures of the mouse ([ADR 0168](adr/0168-mouse-gestures.md))
  - converting and printing without a window ([ADR 0169](adr/0169-work-without-a-window.md))
  - commands suggested beside the selected objects ([ADR 0170](adr/0170-suggested-commands.md))
  - repeated shapes turned into blocks ([ADR 0171](adr/0171-repeated-shapes-into-blocks.md))
  - notes pinned to objects ([ADR 0172](adr/0172-notes-pinned-to-objects.md))
  - details left out when seen from afar ([ADR 0173](adr/0173-details-seen-from-afar.md))
  - quicker maps from the internet ([ADR 0174](adr/0174-quicker-maps-from-the-internet.md))
  - long work in the background, copies of scripts ([ADR 0175](adr/0175-long-work-and-copies-of-scripts.md))
  - the layout of the script editor and its list of errors ([ADR 0176](adr/0176-layout-of-the-script-editor.md))
