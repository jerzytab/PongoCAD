# Plan projektu: MicroCAD

Desktopowy edytor CAD 2D w C++23 i Qt 6 z obsługą DXF.
Specyfikacja, architektura i roadmapa implementacji (wersja 1.0).

| Parametr | Decyzja |
|---|---|
| Platforma | Desktop: Windows, macOS, Linux |
| Język | C++23 |
| GUI | Qt 6 Widgets |
| Build | CMake + vcpkg |
| DXF | libdxfrw (przez adapter) |
| Licencja | GPL-3.0-or-later |
| Charakter | Projekt osobisty (nauka i portfolio) |
| Nazwa robocza | MicroCAD |

## 1. Cel i założenia
- **Cel**: desktopowy program do rysunku technicznego 2D, inspirowany pracą w AutoCAD: rysowanie i edycja obiektów, warstwy, precyzyjne wskazywanie punktów (snapy), linia poleceń oraz import i eksport DXF.
- **Zasady przewodnie**:
  1. Precyzja geometrii ważniejsza niż wygląd.
  2. Rdzeń (model, geometria, polecenia) jest niezależny od Qt i testowalny.
  3. Każda zmiana dokumentu przechodzi przez obiekt `Command`, co daje undo/redo.
  4. Po każdym etapie program działa i ma testy.
  5. Format wewnętrzny jest bogatszy niż DXF, a DXF służy tylko do wymiany danych.

## 2. Zakres MVP (Poziom A)
| Obszar | Funkcje |
|---|---|
| Rysowanie | Line, Polyline (z łukami), Circle, Arc, Rectangle |
| Edycja | Erase, Move, Copy, Rotate, Scale, Mirror |
| Selekcja | Klik, okno (window), przecięcie (crossing), uchwyty (grips) |
| Precyzja | Snapy: endpoint, midpoint, center, intersection; Ortho; siatka; wpisywanie współrzędnych (`x,y`, `@dx,dy`, `@dist<kąt`) |
| Widok | Pan, zoom do kursora, Zoom Extents, siatka |
| Warstwy | Nazwa, kolor, widoczność, blokada; kolor ByLayer |
| Interfejs | Canvas, linia poleceń z aliasami (L, C, M, CO, RO), panel warstw, pasek statusu, styl AutoCAD + wytyczne uczelni (`acad.cuix`) |
| Pliki | Format natywny (JSON), import i eksport DXF (`LINE`, `CIRCLE`, `ARC`, `LWPOLYLINE`, warstwy) |
| Historia | Undo/Redo |

## 3. Architektura modułów (CMake)
- `core_geometry` — `Vec2`, `Angle`, `Line`, `Circle`, `Arc`, przecięcia, odległości, tolerancje (tylko STL)
- `core_model` — `Document`, `Layer`, encje, identyfikatory (`core_geometry`)
- `core_commands` — `Command`, `UndoStack`, polecenia edycyjne (`core_model`)
- `core_index` — Siatka przestrzenna: hit-test, zapytania okienkowe (`core_model`)
- `core_snap` — Silnik snapów, Ortho (`core_model`, `core_index`)
- `io_native` — Zapis i odczyt JSON ze `schema_version` (`core_model`, Qt Core)
- `io_package` — Paczki symboli i skryptów `.mcpack` oraz folder zainstalowanych (`io_native`, `core_commands`)
- `io_dxf` — Adapter do `libdxfrw` (`core_model`, `libdxfrw`)
- `tools` — Narzędzia interaktywne jako automaty stanów (`core_*`)
- `ui` — Canvas, panele, paski narzędzi, linia poleceń, okno główne (`Qt Widgets`, `tools`)
- `app` — `main()`, ustawienia, skróty (`wszystko`)

## 4. Roadmapa MVP
- **Etap 0. Szkielet** — Repozytorium, CMake + presety, vcpkg, clang-format/tidy, Catch2, CI, puste okno Qt
- **Etap 1. Geometria** — `Vec2`, `Angle`, `EPS`/`isClose`, `Line`, `Circle`, `Arc`, odległości, przecięcia
- **Etap 2. Widok** — Własny widget canvas, transformacje świat↔ekran, pan, zoom do kursora, siatka, współrzędne w pasku statusu
- **Etap 3. Model i rysowanie** — `Document`, encje, `Layer`, `Command`, `UndoStack`, obserwatorzy, narzędzia rysunkowe, linia poleceń
- **Etap 4. Selekcja i edycja** — Hit-test, okno i przecięcie, grips; Erase, Move, Copy, Rotate, Scale, Mirror
- **Etap 5. Import DXF** — Integracja `libdxfrw`, `IDxfReader`, adapter, raport importu, Zoom Extents
- **Etap 6. Snapy i precyzja** — Endpoint, midpoint, center, intersection, Ortho, wpisywanie współrzędnych
- **Etap 7. Warstwy** — Panel warstw, kolor ByLayer, widoczność, blokada
- **Etap 8. Zapis i eksport** — JSON ze `schema_version`, `IDxfWriter` i eksport DXF
- **Etap 9. Paczka ZIP i licencje** — zrobione, wersja 0.1.0 ([ADR 0018](adr/0018-release-packages.md)). Instalator i wersja 1.0 dopiero po uzupełnieniu funkcji
- **Etap 10. Uzupełnianie funkcji** — schowek, SZYK, ROZCIĄGNIJ, DOPASUJ (zrobione, [ADR 0019](adr/0019-clipboard-and-changes.md)); edycja, zmiana nazwy i usuwanie bloków (zrobione, [ADR 0020](adr/0020-block-editor.md)); atrybuty bloków (zrobione, [ADR 0021](adr/0021-block-attributes.md)); linie odniesienia (zrobione, [ADR 0022](adr/0022-leaders.md)); tabele z formułami i stylami (zrobione, [ADR 0023](adr/0023-tables.md), [ADR 0024](adr/0024-table-formulas-and-styles.md)); splajny i elipsy w poleceniach edycji (zrobione, [ADR 0025](adr/0025-curves-in-editing.md)); zespolone wymiary i kreskowania (zrobione, [ADR 0026](adr/0026-associative-annotation.md)); odczyt MULTILEADER (zrobione, [ADR 0027](adr/0027-multileaders.md)); zmiana nazw i usuwanie stylów (zrobione, [ADR 0028](adr/0028-style-names.md)); chmurka rewizji i FAZUJ dla łuków (zrobione, [ADR 0029](adr/0029-revision-cloud-and-arc-chamfer.md)); wypełnienie gradientem (zrobione, [ADR 0030](adr/0030-gradients.md)); regiony (zrobione, [ADR 0031](adr/0031-regions.md), [ADR 0032](adr/0032-regions-in-editing-and-autocad.md)); odsunięcie polilinii z łukami (zrobione, [ADR 0033](adr/0033-polyline-offset.md)), linie konstrukcyjne PROSTA i PÓŁPROSTA (zrobione, [ADR 0034](adr/0034-construction-lines.md)), OBWIEDNIA (zrobione, [ADR 0035](adr/0035-boundary.md)); jednostki rysunku JEDN (zrobione, [ADR 0036](adr/0036-units.md)); pomiary ODLEG, POLE, LISTA oraz PODZIEL i ZMIERZ (zrobione, [ADR 0037](adr/0037-measuring.md)); kolejność wyświetlania (zrobione, [ADR 0038](adr/0038-draw-order.md)); szybkie polecenia warstw (zrobione, [ADR 0039](adr/0039-layer-commands.md)); warstwy zamrożone w rzutni (zrobione, [ADR 0040](adr/0040-layers-frozen-in-views.md)); scalanie, usuwanie i spacer po warstwach (zrobione, [ADR 0041](adr/0041-whole-layer-commands.md)); stany warstw i przygaszanie zablokowanych (zrobione, [ADR 0042](adr/0042-layer-states.md)); warstwy niedrukowane (zrobione, [ADR 0043](adr/0043-printed-layers.md)); przyciąganie i wymiarowanie przez rzutnie (zrobione, [ADR 0044](adr/0044-snapping-and-measuring-through-views.md)); przyciąganie Równolegle i Pozorne przecięcie (zrobione, [ADR 0045](adr/0045-parallel-and-apparent-intersection.md)); edycja WTEKST na rysunku z formatowaniem (zrobione, [ADR 0046](adr/0046-text-editor.md)); akapity, listy i ułamki w tekście (zrobione, [ADR 0047](adr/0047-paragraphs-lists-fractions.md)); wiersz poleceń z klikanymi opcjami (zrobione, [ADR 0048](adr/0048-command-line.md)); wpisywanie długości i kąta na rysunku (zrobione, [ADR 0049](adr/0049-typed-length-and-angle.md)); kilka rysunków w zakładkach (zrobione, [ADR 0050](adr/0050-drawing-tabs.md)); skrypty w Pythonie: przeciąganie, własne polecenia i pytania (zrobione, [ADR 0051](adr/0051-python-automation.md)); paczki symboli i panel Biblioteka (zrobione, [ADR 0052](adr/0052-packages.md)); okno „Definicja bloku” (zrobione, [ADR 0053](adr/0053-block-definition-window.md)); paczka znaków punktowych BDOT500 (zrobione, [ADR 0054](adr/0054-bdot500-point-signs.md)); okno Marketplace (zrobione, [ADR 0055](adr/0055-marketplace.md)); teksty i symbole w rodzajach linii oraz znaki liniowe i powierzchniowe BDOT500 (zrobione, [ADR 0056](adr/0056-marks-in-linetypes.md)); własny opis w linii (zrobione, [ADR 0057](adr/0057-own-text-in-line.md)); skarpy, wały i groble (zrobione, [ADR 0058](adr/0058-slopes-between-edges.md)); brama, furtka i wiata (zrobione, [ADR 0059](adr/0059-gates-and-shelters.md)); szerokie przewody rysowane krawędziami (zrobione, [ADR 0060](adr/0060-wide-pipes.md)); kreski skarpy idące za krawędziami (zrobione, [ADR 0061](adr/0061-slopes-that-follow.md)); odnośniki zewnętrzne, etap 1 (zrobione, [ADR 0062](adr/0062-external-references.md)); przycinanie podkładu i odnośniki w DXF (zrobione, [ADR 0063](adr/0063-clipped-references.md)); właściwości projektu i kolor tła (zrobione, [ADR 0064](adr/0064-project-settings.md)); obrazy jako podkład (zrobione, [ADR 0065](adr/0065-images-as-underlays.md)); zakładka z ustawieniami (zrobione, [ADR 0066](adr/0066-settings-tab.md)); język programu i komend, etapy 1 i 2 (zrobione, [ADR 0067](adr/0067-language.md))
