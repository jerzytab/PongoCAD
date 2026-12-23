# MicroCAD

A desktop 2D CAD editor written in **C++23** and **Qt 6 Widgets**, with support for the **DXF** format.

## Goal

An educational and portfolio project modelled on the classic AutoCAD workflow: a dark interface, a command line with aliases, layers, precise object snapping (OSNAP), and a full undo/redo history based on the `Command` pattern. The program speaks Polish and English; the code and these documents are in English.

## Architecture

The computational core and the document model (`src/core/*`) do not depend on Qt at all (they use only the C++23 standard library) and are covered by unit tests in **Catch2**.

- `core_geometry` — geometric primitives (`Vec2`, `Angle`, `Line`, `Circle`, `Arc`), tolerances (`EPS`, `isClose`) and intersections
- `core_model` — `Document`, `Layer`, the entity hierarchy (`Entity`), strong identifiers (`EntityId`, `LayerId`)
- `core_commands` — the `Command` pattern and `UndoStack`
- `core_index` — a spatial index for window queries and hit tests
- `core_snap` — the engine of object snaps (OSNAP) and of Ortho mode
- `core_text` — the language of the program and the dictionary of Polish texts
- `io_native` — writing and reading the native format, compressed JSON (`schema_version`)
- `io_package` — packages of symbols and scripts (`.mcpack`)
- `io_patterns` — linetypes and hatch patterns of AutoCAD (`.lin`, `.pat`, shapes in `.shx`)
- `io_dxf` — an isolated adapter over the `libdxfrw` library (`IDxfReader`, `IDxfWriter`)
- `tools` — interactive drawing and editing tools as state machines
- `automation` — Python scripts
- `assistant` — the AI chat: providers, keys and history
- `ui` — the `Canvas` widget, dockable panels, toolbars, the command line and the main window (`QMainWindow`)
- `app` — the entry point of the application (`main.cpp`)

The detailed specification and roadmap are in [docs/PLAN.md](docs/PLAN.md), the architecture is described in [docs/architecture.md](docs/architecture.md), and the reasons behind decisions in [docs/adr](docs/adr).

## Building (CLion / CMake)

### Requirements
- A compiler that supports **C++23** (GCC 13+, Clang 17+, MSVC 19.38+)
- **CMake 3.25+**
- **Qt 6** (`Core`, `Gui`, `Network`, `Widgets`, `PrintSupport`, `Svg`)
- **Catch2 v3** (downloaded by `FetchContent` or taken from `vcpkg`)

### Quick start in CLion
1. Open the `microcad` folder in CLion.
2. CLion finds the profiles of `CMakePresets.json` by itself (`debug`, `release`, `asan-ubsan`).
3. If you use an external installation of Qt 6 (e.g. `C:/Qt/6.x.x/mingw_64` or `msvc2022_64`), set `CMAKE_PREFIX_PATH` in the CMake settings of CLion or turn on the `vcpkg` integration.
4. Build the target `microcad_app` (to run the program) or `microcad_tests` (unit tests).

## A package to run

```
cmake --preset package -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build --preset package
cpack --preset package
cpack --preset package-source
```

The files are made in `build/package/packages`: `MicroCAD-<version>-win64.zip` (unpack it and run
`MicroCAD.exe`) and the source code that the GPL requires. There is no installer for now.
The version number is set by `project(... VERSION ...)` in the main `CMakeLists.txt`.

## License

The project is available under the **GNU General Public License v3.0 or later** (`GPL-3.0-or-later`). See [LICENSE](LICENSE); the licenses of the libraries used are in [licenses/README.md](licenses/README.md).
