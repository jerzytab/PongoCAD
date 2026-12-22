# ADR 0009: Paleta WŁAŚCIWOŚCI, SZYBKIWYBÓR i śledzenie względem obiektów

## Status
Przyjęta — domknięcie etapu 6.

## Kontekst
Do codziennej pracy brakowało: podglądu i edycji wartości obiektu, wyboru
obiektów po typie/warstwie/kolorze oraz prowadzenia kursora z istniejących
punktów (OTRACK, przedłużenie).

## Decyzja
1. **WŁAŚCIWOŚCI** — logika w `tools` (`EntityProperties.hpp`), bez Qt:
   `describeSelection()` daje wiersze (klucz, grupa, etykieta, wartość albo
   *RÓŻNE*), `makePropertyChange()` zamienia edycję w `ModifyEntitiesCommand`
   (jeden krok cofania, nic nie zmienia → brak polecenia).
   `PropertiesPanel` (dok po prawej, Ctrl+1 / PR) tylko rysuje wiersze;
   przebudowa po zmianie zaznaczenia lub dokumentu idzie przez kolejkę
   zdarzeń, by nie usuwać edytora, z którego przyszła zmiana.
2. Kanwa zgłasza `selectionChanged()` przy najbliższym malowaniu, gdy zmienił
   się numer rewizji `SelectionSet` — każda zmiana wyboru i tak kończy się
   `update()`, więc jeden punkt kontroli łapie wszystkie.
3. **SZYBKIWYBÓR** (QSELECT) — `tools::quickSelect()` z filtrami typ /
   warstwa (=, ≠) / kolor (=, ≠), w rysunku albo w bieżącym wyborze; obiekty
   na warstwach ukrytych, zamrożonych i zablokowanych są pomijane.
4. **Śledzenie** — `core/snap/Tracking.hpp`, bez Qt. Punkt łapie się po
   0,5 s postoju na punkcie OSNAP (ponownie — zwalnia), maks. 7 punktów,
   czyszczone przy starcie polecenia. Promienie: 0/90/180/270° albo kąty
   biegunowe (gdy F10 włączone); przedłużenie tylko z wolnych końców odcinków
   prostych. Przecięcie dwóch promieni ma pierwszeństwo przed jednym.
   Kolejność: dokładny OSNAP → śledzenie → siatka/orto/biegunowe.
5. ZAOKRĄGL działa też na łukach i okręgach (okrąg zostaje cały);
   ZAOKRĄGL/FAZUJ mają opcję „poLilinia” dla wszystkich narożników między
   odcinkami prostymi.

## Konsekwencje
- Przedłużenie łuków (po okręgu) to dalsza praca; tryb „Równolegle” opisuje ADR 0045.
- Nowe właściwości (np. rodzaj linii w etapie 7) dodaje się jednym wierszem
  w `EntityProperties.cpp`; panel się nie zmienia.
