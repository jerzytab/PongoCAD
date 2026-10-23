# OpenCAD2D - zasady projektu

## Kontekst
- Pelny plan: docs/PLAN.md. Pracuj tylko nad biezacym etapem.
- Projekt osobisty (nauka i portfolio), licencja GPL-3.0-or-later.

## Technologia
- C++23, Qt 6 Widgets, CMake + presety, vcpkg, Catch2.
- DXF przez libdxfrw, wylacznie za interfejsami IDxfReader/IDxfWriter w src/io/dxf.

## Architektura
- src/core/* nie zalezy od Qt. Tylko STL.
- Zaleznosci tylko w dol: core -> io/tools -> ui -> app.
- Kazda zmiana Document przez Command (execute/undo). UI nie modyfikuje modelu.
- Model w jednostkach swiata, Y w gore. Piksele tylko w ui.
- Porownania double wylacznie przez isClose() z EPS.
- Bledy oczekiwane przez std::expected, wyjatki tylko dla bledow programisty.

## Styl kodu
- C++ Core Guidelines. RAII, Rule of Zero, brak surowych new/delete.
- const, [[nodiscard]], explicit, override domyslnie. Silne typy (Angle, EntityId).
- Male funkcje, czytelne nazwy. Komentarze tylko "dlaczego".
- Bez singletonow i globalnego stanu. Zaleznosci przez konstruktor.

## Proces
- Najpierw test, potem implementacja. Testy w tests/, odzwierciedlaja src/.
- Przed zakonczeniem zadania: build, clang-format, clang-tidy, ctest (takze ASan/UBSan).
- Warningi traktowane jak bledy. Conventional Commits, male commity.
- Wazne decyzje architektoniczne zapisuj jako ADR w docs/adr/.
- Nie dodawaj funkcji spoza biezacego etapu. Pytaj, gdy plan jest niejednoznaczny.
