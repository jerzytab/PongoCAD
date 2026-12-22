# ADR 0022: Linie odniesienia

## Status
Przyjęta.

## Kontekst
Opis ze strzałką wskazującą element to jeden obiekt: strzałka, linia z załamaniami
i tekst. AutoCAD ma dwa: stary LEADER z osobnym MTEXT i nowszy MULTILEADER.
libdxfrw zna tylko LEADER, a uchwytu tekstu (grupa 340) nie zapisuje.

## Decyzja
1. **Osobny typ `geo::Leader`**: punkty (pierwszy to grot), tekst i jego obrót.
   Rysunek wynika z punktów i stylu, jak w wymiarze: `parts()` zwraca te same
   `DimensionParts`, więc rysowanie, wybór i rozbijanie są wspólne.
2. **Wygląd bierze ze stylu wymiarowego** (tekst, grot, odstęp, skala). Osobnego stylu
   linii odniesienia nie ma. Grot jest zawsze zamknięty, także w stylu z ukośnikami.
3. **Tekst stoi po stronie, w którą biegnie ostatni odcinek**, za krótką linią
   o długości grotu.
4. **WLODN** (MLD, LE): grot, kolejne punkty, Enter, wiersze opisu. `C` cofa punkt.
5. **DXF: LEADER i MTEXT.** Po zapisie `completeFile()` łączy je grupą 340. Przy odczycie
   para staje się jednym obiektem tylko wtedy, gdy rysunek się przez to nie zmieni.
   W przeciwnym razie zostają strzałka i osobny tekst.
6. **Format `.mcad` ma wersję 11.** Starsze pliki nie mają linii odniesienia.

## Konsekwencje
- MULTILEADER nie jest czytany; raport importu podaje, ile ich pominięto.
- LEADER o kształcie splajnu wczytuje się jako łamana, a bez grotu jako polilinia.
- Linia nie jest powiązana z elementem, który wskazuje: nie idzie za nim.
