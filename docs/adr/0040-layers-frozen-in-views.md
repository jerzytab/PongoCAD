# ADR 0040: Warstwy zamrożone w rzutni

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Rzutnie na arkuszu pokazywały zawsze te same warstwy. Na liście warstw brakowało
ikony, którą AutoCAD zamraża warstwę tylko w bieżącej rzutni.

## Decyzja

1. **Lista w rzutni.** `SheetView::frozenLayers` to posortowane numery warstw. Zmienia
   się razem z rzutnią zwykłym poleceniem, więc cofanie, kopiowanie i usuwanie rzutni
   działają bez osobnego kodu.
2. **Rysowanie.** `EntityPainter` pomija te warstwy wewnątrz rzutni. Ekran, podgląd,
   PDF i drukarka używają tego samego kodu. Model i inne rzutnie się nie zmieniają.
3. **Bieżąca rzutnia** to ta otwarta dwukrotnym kliknięciem albo jedyny zaznaczony
   obiekt, jeśli jest rzutnią. Bez niej ikona na liście jest szara, a kliknięcie
   wyjaśnia w linii poleceń, co zrobić.
4. **Lista warstw** dostała czwartą ikonę. Zmiany wchodzą po zamknięciu listy, tak jak
   pozostałe (ADR 0039). Wybór nazwy warstwy wewnątrz otwartej rzutni zmienia tylko
   warstwę bieżącą i nie przenosi samej rzutni.
5. **MCAD**: pole `frozen_layers`, schemat 20 tylko wtedy, gdy jest potrzebne. Numery
   usuniętych warstw są pomijane przy odczycie, a nowa warstwa ich nie dostaje.
6. **DXF**: grupy 331 obiektu VIEWPORT z uchwytami warstw, przed grupą 90.

## Konsekwencje

- W AutoCAD-zie można też zamrozić warstwę na samym arkuszu. Tego nie mamy, więc
  przy odczycie DXF taka informacja przepada.
- Kolor, rodzaj i szerokość linii warstwy nie mogą być inne w każdej rzutni.
- WARSTWAPOPRZ nie cofa zamrożenia w rzutni; robi to COFNIJ.
