# MicroCAD

Desktopowy edytor CAD 2D napisany w **C++23** oraz **Qt 6 Widgets** z obsługą formatu **DXF**.

## Cel projektu

Projekt edukacyjno-portfoliowy wzorowany na klasycznym przepływie pracy z AutoCAD (interfejs z ciemnym motywem, linia poleceń z aliasami, warstwy, precyzyjne przyciąganie obiektów OSNAP, operacje z pełną historią Undo/Redo w oparciu o wzorzec `Command`).

## Architektura

Rdzeń obliczeniowy i model dokumentu (`src/core/*`) są całkowicie niezależne od biblioteki Qt (używają wyłącznie standardowej biblioteki C++23) i pokryte testami jednostkowymi w **Catch2**.

- `core_geometry` — prymitywy geometryczne (`Vec2`, `Angle`, `Line`, `Circle`, `Arc`), tolerancje (`EPS`, `isClose`) i przecięcia
- `core_model` — `Document`, `Layer`, hierarchia encji (`Entity`), silne identyfikatory (`EntityId`, `LayerId`)
- `core_commands` — wzorzec `Command` oraz `UndoStack`
- `core_index` — indeks przestrzenny do zapytań okienkowych i hit-testu
- `core_snap` — silnik punktów charakterystycznych (OSNAP) i trybu Ortho
- `io_native` — zapis i odczyt natywnego formatu JSON (`schema_version`)
- `io_package` — paczki symboli i skryptów (`.mcpack`)
- `io_dxf` — izolowany adapter nad biblioteką `libdxfrw` (`IDxfReader`, `IDxfWriter`)
- `tools` — interaktywne narzędzia rysunkowe i edycyjne jako automaty stanów
- `ui` — własny widget `Canvas`, dokowalne panele, wstążka/paski narzędzi, linia poleceń i okno główne (`QMainWindow`)
- `app` — punkt wejścia aplikacji (`main.cpp`)

Szczegółowa specyfikacja i roadmapa znajdują się w pliku [docs/PLAN.md](docs/PLAN.md), a opis architektury w [docs/architecture.md](docs/architecture.md).

## Budowanie projektu (CLion / CMake)

### Wymagania
- Kompilator wspierający **C++23** (GCC 13+, Clang 17+, MSVC 19.38+)
- **CMake 3.25+**
- **Qt 6** (`Core`, `Gui`, `Network`, `Widgets`, `PrintSupport`, `Svg`)
- **Catch2 v3** (pobierane automatycznie przez `FetchContent` lub z `vcpkg`)

### Szybki start w CLion
1. Otwórz folder `microcad` w CLion.
2. CLion automatycznie wykryje profile z `CMakePresets.json` (`debug`, `release`, `asan-ubsan`).
3. Jeśli używasz zewnętrznej instalacji Qt 6 (np. `C:/Qt/6.x.x/mingw_64` lub `msvc2022_64`), ustaw `CMAKE_PREFIX_PATH` w ustawieniach CMake w CLion lub aktywuj integrację `vcpkg`.
4. Zbuduj cel `microcad_app` (uruchomienie aplikacji) lub `microcad_tests` (testy jednostkowe).

## Paczka do uruchomienia

```
cmake --preset package -DCMAKE_PREFIX_PATH=C:/Qt/6.12.0/mingw_64
cmake --build --preset package
cpack --preset package
cpack --preset package-source
```

Pliki powstają w `build/package/packages`: `MicroCAD-<wersja>-win64.zip` (rozpakuj i uruchom
`MicroCAD.exe`) i kod źródłowy wymagany przez GPL. Instalatora na razie nie ma.
Numer wersji ustawia `project(... VERSION ...)` w głównym `CMakeLists.txt`.

## Licencja

Projekt udostępniany na licencji **GNU General Public License v3.0 or later** (`GPL-3.0-or-later`). Szczegóły w pliku [LICENSE](LICENSE), a licencje użytych bibliotek w [licenses/README.md](licenses/README.md).
