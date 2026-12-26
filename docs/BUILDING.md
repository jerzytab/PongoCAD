# Building PongoCAD

PongoCAD is written in **C++23** with **Qt 6 Widgets** and built with **CMake**.

## Requirements
- A compiler that supports **C++23** (GCC 13+, Clang 17+, MSVC 19.38+)
- **CMake 3.25+**
- **Qt 6** (`Core`, `Gui`, `Network`, `Widgets`, `PrintSupport`, `Svg`)
- **Catch2 v3**, for the tests (downloaded by `FetchContent` or taken from `vcpkg`)

## In CLion
1. Open the folder of the repository in CLion.
2. CLion finds the profiles of `CMakePresets.json` by itself (`debug`, `release`, `asan-ubsan`).
3. If you use an external installation of Qt 6 (e.g. `C:/Qt/6.x.x/mingw_64` or `msvc2022_64`), set `CMAKE_PREFIX_PATH` in the CMake settings of CLion or turn on the `vcpkg` integration.
4. Build the target `pongocad_app` (the program) or `pongocad_tests` (unit tests).

## A version for users

`make-release.cmd` in the main folder does everything. Double-click it, or run it in a terminal:

```
make-release.cmd
```

The files are made in `build\package\packages`:

| File | What it is |
| --- | --- |
| `PongoCAD-<version>-win64.exe` | the installer |
| `PongoCAD-<version>-win64.zip` | the same program to unpack and run, `PongoCAD.exe` |
| `PongoCAD-<version>-source.zip` | the source code, which the GPL requires; publish it next to the others |
| `*.sha256` | sums to check that a file was downloaded whole |

It needs:
- **Qt 6 for MinGW** in `C:\Qt` (the newest one is taken; another with `set QT_DIR=...`)
- **CLion**, for its compiler, CMake and Ninja (another folder with `set TOOLS_DIR=...`)
- **[Inno Setup 6](https://jrsoftware.org/isdl.php)**, for the installer. Without it the other files are still made.

The first build takes long, the next ones only build what has changed.

To make a new version, change the number in `project(... VERSION ...)` in the main `CMakeLists.txt` and run the file again.
The program, the installer and the names of files take it from there. The installer replaces an older version and keeps the
settings of the user.

Do not give anybody `PongoCAD.exe` alone, nor one built in CLion for work: it needs the libraries that lie next to it.

The user chooses the languages of the program in the installer. Without windows, for example in a school, it can be done with
`PongoCAD-<version>-win64.exe /VERYSILENT /CURRENTUSER /PROGRAMLANGUAGES=pl,en`.

The files are not signed, so Windows may warn that the publisher is unknown.

### Step by step

```
cmake --preset package -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build --preset package
cpack --preset package
cpack --preset package-source
cpack --preset installer
```

## A package for Fedora

On Windows, with [Docker Desktop](https://www.docker.com/products/docker-desktop/) running:

```
make-release-fedora.cmd
```

It builds PongoCAD in a container and puts `pongocad-<version>-1.fc<fedora>.x86_64.rpm` in `build\fedora`. The first time it
downloads Fedora with a compiler and Qt (about 0.5 GB). A package fits one release of Fedora; another one than the newest is
chosen with `set FEDORA=44`.

On Fedora itself the package lands in `build/fedora/packages`:

```
sudo dnf install $(cat packaging/linux/fedora-packages.txt)
sh make-release-fedora.sh
```

Installing it, and removing it again:

```
sudo dnf install ./pongocad-0.1.0-1.fc45.x86_64.rpm
sudo dnf remove pongocad
```

## Where things are

The computational core and the document model (`src/core/*`) do not depend on Qt and are covered by
unit tests in **Catch2**.

- `core_geometry` — geometric primitives (`Vec2`, `Angle`, `Line`, `Circle`, `Arc`), tolerances (`EPS`, `isClose`) and intersections
- `core_model` — `Document`, `Layer`, the entity hierarchy (`Entity`), strong identifiers (`EntityId`, `LayerId`)
- `core_commands` — the `Command` pattern and `UndoStack`
- `core_index` — a spatial index for window queries and hit tests
- `core_snap` — the engine of object snaps (OSNAP) and of Ortho mode
- `core_text` — the language of the program and the dictionary of Polish texts
- `io_native` — writing and reading the native format, compressed JSON (`schema_version`)
- `io_package` — packages of symbols and scripts (`.pongopack`)
- `io_patterns` — linetypes and hatch patterns of AutoCAD (`.lin`, `.pat`, shapes in `.shx`)
- `io_dxf` — an isolated adapter over the `libdxfrw` library (`IDxfReader`, `IDxfWriter`)
- `tools` — interactive drawing and editing tools as state machines
- `automation` — Python scripts
- `assistant` — the AI chat: providers, keys and history
- `ui` — the `Canvas` widget, dockable panels, toolbars, the command line and the main window (`QMainWindow`)
- `app` — the entry point of the application (`main.cpp`)

More in [architecture.md](architecture.md); the reasons behind decisions are in [adr](adr), the plan in [PLAN.md](PLAN.md).
