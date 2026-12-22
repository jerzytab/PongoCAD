# ADR 0041: Scalanie, usuwanie i spacer po warstwach

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Po ADR 0039 i 0040 w menu obróbki warstwy pięć pozycji nadal było szarych.

## Decyzja

1. **SCALWARSTWY i USUŃWARSTWĘ** to jedno narzędzie (`LayerContentTools.cpp`). Warstwy
   wskazuje się obiektem albo nazwą, a przed zmianą program podaje liczbę obiektów
   i pyta o zgodę (domyślnie Nie). Zmianę tworzą `mergeLayers()` i `deleteLayers()`
   w `LayerCommands.hpp`; obejmuje ona też definicje bloków i jest jednym krokiem
   cofania.
2. **Warstwa 0** zawsze zostaje. Bieżącej nie można usunąć, ale można ją scalić:
   bieżącą staje się wtedy docelowa.
3. **KOPIUJNAWARSTWĘ** kopiuje w to samo miejsce (Enter) albo o wektor. Nieznana nazwa
   zakłada nową warstwę. `freeLayerId()` daje jej numer, którego nie pamięta żadna
   rzutnia.
4. **IZOLUJWRZUTNI** wskazuje obiekt modelu przez rzutnię (`ToolHost::pickThroughView`)
   i zamraża jego warstwę we wszystkich innych rzutniach, także na innych arkuszach.
5. **SPACERWARSTW** nie zmienia rysunku: `EntityPainter::showOnly` pokazuje wybrane
   warstwy bez względu na ich stan. Dopiero zamknięcie okna bez przywracania widoku
   zapisuje widoczność warstw jako jeden krok.
6. Nazwy są własne, skróty to angielskie nazwy AutoCAD-a (LAYMRG, LAYDEL, COPYTOLAYER,
   LAYVPI, LAYWALK).

## Konsekwencje

- Blok, którego wszystkie obiekty leżały na usuniętej warstwie, zostaje pusty.
- Podczas spaceru nie można przesuwać widoku ani wskazywać warstw na rysunku.
- Brakuje jeszcze zapisanych stanów warstw (STANWARSTW) i przygaszania zablokowanych.
