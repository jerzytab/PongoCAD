# ADR 0039: Szybkie polecenia warstw

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Warstwy dało się zmieniać tylko w oknie WARSTWA i na liście w pasku. Pozycje menu
Format → Narzędzia obróbki warstwy były wyszarzone, a kilka z nich miało mylące
nazwy (zamrażanie było podpisane jako blokowanie).

## Decyzja

1. **Wskazanie obiektu wybiera warstwę.** WARSTWABIEŻ, WYŁĄCZWARSTWĘ, ZAMROŹWARSTWĘ,
   ZABLOKUJWARSTWĘ i ODBLOKUJWARSTWĘ to jedno narzędzie w `LayerTools.cpp`. Wyłączanie
   i zamrażanie powtarza pytanie do Enter i ma opcję Cofaj. Obiekty zaznaczone
   wcześniej są obsługiwane od razu i polecenie się kończy.
2. **Bieżąca warstwa.** Jak w AutoCAD-zie: wyłączenie wymaga potwierdzenia
   (domyślnie Nie), a zamrozić jej nie można.
3. **Zablokowane warstwy** można wskazać tylko w tych poleceniach
   (`ToolHost::pickEntityOnAnyLayer`), bo inaczej nie dałoby się ich odblokować.
4. **IZOLUJWARSTWĘ wyłącza pozostałe warstwy.** AutoCAD domyślnie je blokuje
   i przygasza, a wyłączanie ma jako ustawienie. Przygaszania jeszcze nie mamy.
   Gdy bieżąca warstwa znika, bieżącą staje się jedna z izolowanych.
   ODIZOLUJWARSTWĘ włącza tylko to, co wyłączyło izolowanie.
5. **WARSTWAPOPRZ** korzysta z `LayerHistory`: okno notuje tabelę warstw po każdej
   zmianie dokumentu (do 100 stanów). Powrót nie rusza obiektów, nazw ani warstw
   dodanych później i sam jest krokiem, który można cofnąć.
6. **Nazwy** są własne, a skrótami są angielskie nazwy AutoCAD-a (LAYOFF, LAYISO…).
   Z polskich nazw AutoCAD-a udało się potwierdzić tylko WARIZO.

7. **Lista warstw w pasku** (`LayerCombo`): na rozwiniętej liście klika się żarówkę,
   słońce i kłódkę, ile razy trzeba. Zmiany wchodzą razem po zamknięciu listy, jako
   jeden krok do cofnięcia; wybrana przy okazji warstwa bieżąca dołącza do niego.
   Kwadrat koloru zamyka listę i otwiera wybór koloru. Zamrożona warstwa nie może być
   bieżąca. Obiekty na warstwie ukrytej lub zablokowanej tracą zaznaczenie.

## Konsekwencje

- Historia warstw i izolowanie nie są zapisywane w pliku. Po ponownym otwarciu
  rysunku wyłączone warstwy włącza WŁĄCZWSZYSTKIE.
- Wejście do edytora bloku i wyjście z niego zeruje historię warstw.
- Ikonę zamrażania w bieżącej rzutni dodaje [ADR 0040](0040-layers-frozen-in-views.md).
- Bez obsługi pozostają: spacer warstw, scalanie, usuwanie, kopiowanie na warstwę,
  izolowanie w rzutni i stany warstw.
