# ADR 0042: Stany warstw i przygaszanie zablokowanych

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Ustawienia warstw (co widać, co jest zablokowane, kolory) zmienia się zależnie od
zadania, np. do rysowania i do druku. Brakowało też znaku, że obiektu nie da się
zmienić, bo jego warstwa jest zablokowana.

## Decyzja

1. **Stan** (`model::LayerState`) to nazwa, opis, bieżąca warstwa i kopia tabeli warstw.
   Rysunek ma ich listę (`Document::layerStates`), zmienianą przez `SetLayerStatesCommand`.
2. Warstwy rozpoznajemy po **numerach**, więc zmiana nazwy warstwy nie psuje stanu.
   Dlatego numer usuniętej warstwy, którą stan pamięta, nie wraca do obiegu.
3. **Przywracanie** (`layersOfState`) nie dodaje ani nie usuwa warstw. Można wybrać,
   które ustawienia wracają, i wyłączyć warstwy powstałe później. Bieżąca warstwa nigdy
   nie zostaje zamrożona. Całość, razem ze zmianami na liście, to jeden krok cofania.
4. **STANWARSTW** (LAYERSTATE) to okno z listą stanów. Działa na kopii listy, a zmiany
   wchodzą do rysunku po jego zamknięciu. Podczas edycji bloku jest niedostępne.
5. **Pliki.** Format natywny ma wersję 21, używaną tylko wtedy, gdy rysunek ma stany.
   W DXF stany to rekordy XRECORD w słowniku ACAD_LAYERSTATES, który należy do tabeli
   warstw; tak zapisuje je AutoCAD 2027. libdxfrw ich nie zna, więc dopisuje je
   `completeFile()`, a odczytuje `layerStatesIn()`.
6. **Przygaszanie.** Kolor obiektów na zablokowanych warstwach jest w połowie drogi do
   tła, jak przy LAYLOCKFADECTL = 50. Dotyczy tylko ekranu, nie wydruku. Przełącza je
   PRZYGASZANIE.

## Konsekwencje

- Warstwy zamrożone w rzutniach arkusza nie należą do stanu.
- Stanów nie można jeszcze wymieniać między rysunkami plikiem `.las`.
- Stopnia przygaszenia nie można zmienić, a przełącznik wraca do włączonego po
  ponownym uruchomieniu.
- Warstwy zamrożone w rzutniach odczytujemy teraz z uchwytów, które podaje libdxfrw,
  a nie z surowego tekstu. Dzięki temu nazwy ze starszych stron kodowych nie tworzą
  zbędnych warstw.
