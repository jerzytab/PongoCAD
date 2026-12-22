# ADR 0047: Akapity, listy i ułamki w tekście

- Status: przyjęty
- Data: 2026-12-22
- Uzupełnia: [ADR 0046](0046-text-editor.md)

## Decyzja

1. **Akapity**: `Text::paragraphs` ma po kolei formaty akapitów (`ParagraphFormat`): stronę
   ramki, listę i wcięcie. Brakujące na końcu są zwykłe, więc stare teksty się nie zmieniają.
   Bez własnej strony akapit stoi tak jak cały tekst.
2. **Listy**: numer nie jest częścią treści, tylko wynika z miejsca akapitu. Numeracja
   zaczyna się od nowa po każdym akapicie spoza listy.
3. **Justowanie** rozsuwa słowa; ostatni wiersz akapitu zostaje bez zmian.
4. **Ułamek** to fragment z `TextScript::Stack`, w treści czytelny jako `1/2` (kreska),
   `1#2` (ukośnik) lub `+0,1^-0,2` (jedno nad drugim). Szukanie i inne programy widzą
   zwykłe litery. Wymiary układu zmierzono w AutoCAD-zie 2027.
5. **Edytor**: ułamek jest jednym znakiem (`FractionObject`), rysowanym tak jak na rysunku.
   Przycisk ½ składa go i rozkłada. Format akapitu jest we własności bloku Qt.
6. **DXF**: `\p` ze stroną i wcięciem, numer listy jako litery z tabulatorem, tak jak
   w AutoCAD-zie. Przy odczycie akapit staje się listą tylko wtedy, gdy ma wiszące wcięcie
   i kolejny numer; inaczej litery zostają w treści.
7. **Format własny**: schemat 25, tylko gdy tekst ma formaty akapitów lub ułamki.

## Ograniczenia

- Lista ma jeden poziom i zawsze zaczyna się od 1.
- Rozstrzelenie (`qd`) jest czytane jako justowanie.
- Dwa ułamki stojące tuż obok siebie dostają między siebie spację.
- Pędzel formatu przenosi wygląd liter, a nie akapitu.
