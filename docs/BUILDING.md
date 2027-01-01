# Building PongoCAD

PongoCAD is written in **C++23** with **Qt 6 Widgets** and built with **CMake**.

## Requirements
- A compiler that supports **C++23** (GCC 14+, Clang 17+, MSVC 19.38+)
- **CMake 3.25+**
- **Qt 6.8+** (`Core`, `Gui`, `Network`, `Widgets`, `PrintSupport`, `Svg`), and `Pdf` if PDF files are to be attached to drawings.
  In the Qt installer it is Extensions > Qt PDF. Without it everything else works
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

The files are not signed, so Windows may warn that the publisher is unknown. A signed list of their sums is made by
`release.cmd sign` ([RELEASING](RELEASING.md)).

### Step by step

```
cmake --preset package -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build --preset package
cpack --preset package
cpack --preset package-source
cpack --preset installer
```

## Packages for Linux

On Windows, with [Docker Desktop](https://www.docker.com/products/docker-desktop/) running:

```
make-release-linux.cmd
```

It builds PongoCAD in containers and puts four files in `build\linux`:

- `pongocad-<version>-1.fc45.x86_64.rpm` for Fedora 45. A package fits one release of Fedora;
- `pongocad_<version>_amd64.deb` for Debian 13 and Ubuntu 25.04 or newer. Older ones have no Qt 6.8;
- `pongocad-<version>-1-x86_64.pkg.tar.zst` for Arch Linux of the same day or newer;
- `PongoCAD-<version>-x86_64.AppImage`, one file that runs without installing on Ubuntu 24.04, Fedora 40 and newer systems.

The first time it downloads the systems with a compiler and Qt (about 2 GB). `make-release-linux.cmd debian` makes only one of
them (`fedora`, `debian`, `arch`, `appimage`).
Before a release run `set FRESH=1` first: the AppImage contains libraries of Debian, and this downloads the repaired ones.

On Linux itself the package of that system lands in `build/linux/packages`:

```
sudo dnf install $(cat packaging/linux/fedora-packages.txt)    # Fedora
sudo apt install $(cat packaging/linux/debian-packages.txt)    # Debian and Ubuntu
sudo pacman -S --needed $(cat packaging/linux/arch-packages.txt)    # Arch Linux
sh make-release-linux.sh
```

Installing it, and removing it again:

```
sudo dnf install ./pongocad-0.1.0-1.fc45.x86_64.rpm
sudo dnf remove pongocad

sudo apt install ./pongocad_0.1.0_amd64.deb
sudo apt remove pongocad

sudo pacman -U ./pongocad-0.1.0-1-x86_64.pkg.tar.zst
sudo pacman -R pongocad
```

## Looking for crashes with damaged files

On Linux with Clang, for example 60 seconds for each of the four programs:

```
cmake --preset fuzz
cmake --build --preset fuzz
sh tests/fuzz/run.sh build/fuzz/tests/fuzz 60
```

A file that breaks the program is left in the folder `found`. To see it again: `build/fuzz/tests/fuzz/pongocad_fuzz_dxf found/<file>`.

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
- `io_pdf` — the lines drawn on pages of PDF files, for snapping to them
- `io_geo` — files of maps, GeoPackage, SHP, GML and GeoJSON, and descriptions of WMS, WMTS and WFS services (ADR 0150-0154)
- `io_dxf` — an isolated adapter over the `libdxfrw` library (`IDxfReader`, `IDxfWriter`)
- `io/dwg` — the program `pongocad-dwg`, built from the sources of LibreDWG (downloaded by `FetchContent`); it has to stay beside PongoCAD, which opens and saves DWG files with it (ADR 0147, 0148)
- `geodesy` — coordinate systems of maps, over the PROJ library (downloaded by `FetchContent` together with SQLite and built once)
- `tools` — interactive drawing and editing tools as state machines
- `automation` — Python scripts
- `assistant` — the AI chat: providers, keys and history
- `ui` — the `Canvas` widget, dockable panels, toolbars, the command line and the main window (`QMainWindow`)
- `app` — the entry point of the application (`main.cpp`)

More in [architecture.md](architecture.md); the reasons behind decisions are in [adr](adr), the plan in [PLAN.md](PLAN.md).
