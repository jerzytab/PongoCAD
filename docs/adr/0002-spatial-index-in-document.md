# ADR 0002: Indeks przestrzenny utrzymywany przez `Document`, encje posortowane po ID

- **Status**: Zaakceptowane
- **Data**: 2026-12-20

## Kontekst

Snap, hit-test i zaznaczanie oknem przechodziły po wszystkich encjach przy każdym ruchu myszy. Przy 50 tys. obiektów (cel z `PLAN.md`) w buildzie Release snap zajmował ok. 9 ms na ruch myszy, a hit-test ok. 3 ms. `Document::findEntity` i usuwanie działały liniowo, a cofnięcie „Wymaż” przenosiło przywrócone obiekty na koniec listy (zmiana kolejności rysowania).

Indeks musi być zawsze zgodny z dokumentem. W projekcie nie ma jeszcze mechanizmu obserwatorów, a każda ścieżka zmian (polecenia, undo/redo, przyszły import DXF) przechodzi przez metody `Document`.

## Decyzja

1. **`core_index` zależy tylko od `core_geometry`.** `SpatialIndex` to haszowana siatka jednorodna nad prostokątami ograniczającymi z kluczem `std::uint64_t`. Obiekty obejmujące więcej niż 256 komórek (lub o nieskończonych granicach) trafiają na osobną listę sprawdzaną przy każdym zapytaniu.
2. **`Document` jest właścicielem indeksu** i aktualizuje go w każdej metodzie zmieniającej encje. Na zewnątrz udostępnia `queryEntities(BoundingBox)`, które zwraca kandydatów w kolejności rysowania. Kierunek zależności: `core_model → core_index → core_geometry`.
3. **Do indeksu trafia `searchBounds(geometry)`**, czyli prostokąt geometrii poszerzony o punkty snapa leżące poza obiektem (środek łuku).
4. **Encje są przechowywane posortowane po `EntityId`.** ID tylko rosną, więc jest to kolejność utworzenia i rysowania. `findEntity` używa wyszukiwania binarnego, a `restoreEntity/restoreEntities` wstawiają encję z powrotem na jej miejsce. Doszły operacje wsadowe `removeEntities` / `restoreEntities` (jedno przejście zamiast O(n·k)).

## Konsekwencje

- **Pozytywne** (Release, 50 tys. obiektów, `microcad_benchmarks`): snap ok. 9,2 ms → 2 µs na ruch myszy, hit-test ok. 3 ms → 1,3 µs, `findEntity` 15 µs → 14 ns, usunięcie i przywrócenie 1000 obiektów 68 ms → 1,8 ms. Cofnięcie usunięcia nie zmienia już kolejności rysowania.
- **Negatywne**: budowa dokumentu z 50 tys. obiektów trwa ok. 30 ms zamiast ok. 5 ms (koszt indeksowania). Przy imporcie DXF można dodać wsadowe budowanie indeksu.
- **Ograniczenia**: rozmiar komórki jest stały (50 jednostek). Rysunki w bardzo innej skali (np. kilometry albo mikrometry) dadzą więcej kandydatów na zapytanie. Wyniki pozostaną poprawne, tylko zapytania będą wolniejsze. Gdy pojawi się potrzeba, można dodać przebudowę indeksu z rozmiarem komórki dobranym do zakresu rysunku.
- **Przyszłość**: polecenia zmiany kolejności rysowania (DRAWORDER) naruszą założenie „kolejność = ID”. Wtedy kolejność trzeba będzie przechowywać osobno, a `findEntity` przełączyć na mapę `EntityId → pozycja`. (Zrobione inaczej: [ADR 0038](0038-draw-order.md).)
