# ADR 0006: Formaty plików: natywny JSON i DXF przez libdxfrw

- **Status**: Zaakceptowane
- **Data**: 2026-12-21

## Kontekst

MicroCAD musi zapisywać rysunki bez strat i wymieniać je z AutoCAD-em. AutoCAD czyta i zapisuje DXF. DWG jest formatem zamkniętym.

## Decyzja

1. **Format natywny `.mcad`** to JSON (`io_native`, Qt Core):
   - Pola: `format: "microcad-drawing"` i `schema_version` (obecnie 4, zob. ADR 0010, 0011 i 0012). Plik z nowszą wersją jest odrzucany z komunikatem, a nie czytany częściowo.
   - Zapisujemy warstwy z identyfikatorami, obiekty, aktywną warstwę i kolor. Liczby `double` przechodzą bez strat.
   - Zapis jest atomowy (`QSaveFile`): przerwany zapis nie niszczy poprzedniej wersji pliku.
   - Błędy wczytywania są po polsku i podają ścieżkę w JSON (np. `entities[3].radius`).
2. **DXF** idzie przez libdxfrw (GPL-2.0-or-later, projekt LibreCAD) i jest schowany za `IDxfReader` / `IDxfWriter` (`io_dxf`). Bibliotekę dołączamy przez `FetchContent` na przypiętym commicie (tag LC2.2.0). Budujemy ją jako osobny cel `opencad2d_libdxfrw` z wyłączonymi ostrzeżeniami, bo jej własny CMakeLists wymaga CMake < 4 i włącza `-Werror`.
   - Zapisujemy DXF AutoCAD 2007 (AC1021, ASCII). Tekst jest w UTF-8, więc polskie nazwy warstw przechodzą.
   - Kolory: jeśli kolor jest w palecie ACI, zapisujemy indeks ACI. W przeciwnym razie zapisujemy true color (kod 420) i najbliższy ACI.
   - Import obejmuje LINE, CIRCLE, ARC, LWPOLYLINE i POLYLINE 2D, z wybrzuszeniami. Pozostałe typy są liczone w raporcie importu (`ImportReport::skippedByType`), a interfejs je pokazuje.
   - Rysunek, z którego coś pominięto, nie jest przypisany do pliku źródłowego. Pierwsze „Zapisz” pyta o nową nazwę, żeby nie skasować w oryginale obiektów, których MicroCAD jeszcze nie rozumie.
   - libdxfrw otwiera pliki przez `const char*`, co na Windows psuje ścieżki z polskimi znakami. Dlatego adapter kopiuje plik do tymczasowego pliku o nazwie ASCII i pracuje na nim.
3. **Autozapis** co 5 minut, tylko gdy są niezapisane zmiany, do `AppLocalData/autosave/autosave.mcad`. Kopia jest usuwana po zapisie i po normalnym zamknięciu. Jeśli jest przy starcie, MicroCAD proponuje odzyskanie.

## Konsekwencje

- Licencja: libdxfrw jest na GPL-2.0-or-later, więc dystrybucja MicroCAD z tą biblioteką podlega GPL. Wydanie 1.0 (etap 9) musi zawierać tekst licencji i kod źródłowy.
- DWG nie jest obsługiwany (libdxfrw czyta tylko część wersji DWG). Użytkownik konwertuje DWG → DXF w innym programie.
- Elipsy, splajny, teksty, bloki i wymiary są na razie pomijane przy imporcie. Dojdą w etapach 7–8.
