# Architektura MicroCAD

## Podział warstwowy i kierunek zależności

```
app
 └─► ui (Qt 6 Widgets)
      ├─► tools (C++23)
      ├─► io_package (paczki .mcpack) ─► io_native (Qt 6 Core JSON, format .mcad)
      └─► io_dxf (adapter libdxfrw, ADR 0006)
           └─► core_snap / core_commands
                └─► core_model
                     └─► core_index
                          └─► core_geometry (C++23 STL only)
```

`core_model` (`Document`) jest właścicielem indeksu przestrzennego i utrzymuje go przy każdej zmianie encji (ADR 0002).

Wszystkie moduły `core_*` oraz `tools` nie posiadają zależności od Qt, co gwarantuje szybkie wykonywanie testów jednostkowych oraz pełną separację logiki domenowej od warstwy prezentacji.

## Kluczowe założenia

1. **Jednostki świata vs. piksele ekranu**:
   - Model przechowuje współrzędne w jednostkach świata (`double`, oś `Y` skierowana w górę).
   - Konwersja do współrzędnych ekranu (piksele, oś `Y` skierowana w dół) odbywa się wyłącznie w `ui::Viewport` (testy: `microcad_ui_tests`).
2. **Modyfikacje stanu przez wzorzec `Command`**:
   - Obiekt `Document` jest modyfikowany wyłącznie za pośrednictwem obiektów implementujących interfejs `Command` (`execute()` / `undo()`), zarządzanych przez `UndoStack`.
3. **Porównywanie liczb zmiennoprzecinkowych**:
   - Bezpośrednie użycie `==` dla `double` jest zabronione; stosujemy `isClose(a, b, eps)` ze stałą `kDefaultEps = 1e-9`.
4. **Zapytania przestrzenne przez `Document::queryEntities`**:
   - Snap, hit-test i zaznaczanie oknem pobierają kandydatów z indeksu, a dopiero na nich wykonują dokładne testy geometryczne. Pętla po `entities()` jest zarezerwowana dla operacji na całym rysunku (np. Zaznacz wszystko, rysowanie).
5. **Wydajność**:
   - `microcad_benchmarks` (budowany razem z testami, uruchamiany ręcznie: `microcad_benchmarks "[!benchmark]"`) mierzy operacje rdzenia na 50 tys. obiektów. Pomiary wykonuj w buildzie Release.
6. **Narzędzia rysowania i edycji w module `tools`** (ADR 0003):
   - Każde polecenie interaktywne (LINIA, PRZESUŃ, ODSUNIĘCIE, …) to klasa `tools::Tool`. Narzędzie dostaje punkty, liczby i słowa kluczowe, a do świata zewnętrznego sięga przez interfejs `tools::ToolHost` (dokument, zaznaczenie, `execute(Command)`, komunikaty linii poleceń).
   - Podgląd (gumka, „duchy” obiektów, etykiety wymiarów) narzędzie zwraca jako dane (`ToolPreview`), a `CanvasWidget` tylko je rysuje.
   - Wpisywane współrzędne (`x,y`, `@dx,dy`, `d<kąt`, liczby) parsuje `tools::parseToolInput`.
   - Nazwy poleceń, aliasy i podpowiedzi pochodzą z jednej tabeli `tools::standardCommands()`.
7. **Rysowanie płótna** (ADR 0004):
   - Tło, siatka, obiekty i zwykłe uchwyty pochodzą z pixmapy w cache. Jest rysowana od nowa tylko wtedy, gdy zmieni się rewizja dokumentu, zaznaczenia lub widoku albo rozmiar. Wszystko, co zależy od kursora, rysujemy co klatkę jako nakładkę.
   - Rysowane są tylko obiekty z `Viewport::visibleWorldBounds()`. Obiekty używają kosmetycznego pióra 1 px (szybka ścieżka QPainter).
   - `microcad_ui_benchmarks "[!benchmark]"` (build Release z GUI) mierzy czas klatki na 50 tys. obiektów.
8. **Pliki** (ADR 0006):
   - `.mcad` (JSON) zapisuje rysunek bez strat. DXF służy do wymiany z AutoCAD-em.
   - Interfejs wybiera format po rozszerzeniu przez `ui::loadDrawing` / `ui::saveDrawing` (`DocumentFile.hpp`). Okno główne nie zna libdxfrw ani JSON.
   - Wczytany dokument zastępuje bieżący w `MainWindow::replaceDocument`: czyści historię cofania, a płótno zapomina zaznaczenie i aktywne narzędzie.
   - „Zmieniony” znaczy: rewizja dokumentu różni się od tej z ostatniego zapisu.
9. **Uczciwy interfejs** (ADR 0007):
   - Kontrolki uruchamiające polecenie podpina `MainWindow::bindCommand`. Polecenie bez obsługi jest wyszarzone z podpowiedzią „wkrótce”.
   - Obsługi poleceń są rejestrowane przed budową interfejsu i tylko pod nazwami z `tools::standardCommands()`.
