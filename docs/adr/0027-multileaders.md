# ADR 0027: Odczyt MULTILEADER

## Status
Przyjęta. Uzupełnia [ADR 0022](0022-leaders.md).

## Decyzja
1. **`DxfMultileaders` podstawia za MULTILEADER tekst z numerem**, zanim plik trafi do
   libdxfrw, tak jak `DxfAttributes` i `DxfTables`. Warstwa, kolor, układ i kolejność
   rysowania zostają.
2. **Każda strzałka staje się `geo::Leader`.** Pierwsza dostaje tekst, jeśli rysunek się
   przez to nie zmieni. W przeciwnym razie tekst zostaje osobnym obiektem w swoim miejscu.
3. **Opis blokiem** staje się wstawieniem bloku z atrybutami.
4. **Rozmiary trafiają do stylu wymiarowego „Wielolinia <nazwa stylu>”**, z numerem, gdy
   obiekt ma własne rozmiary.

## Konsekwencje
- Po zapisie do DXF powstają LEADER i MTEXT, a nie MULTILEADER.
- Kilka strzałek jednego opisu to osobne obiekty.
- Linia w kształcie splajnu staje się łamaną. Własne groty i kolory linii przepadają.
- Odczyt sprawdzono na plikach napisanych w testach według opisu formatu, nie na pliku
  z AutoCAD-a.
