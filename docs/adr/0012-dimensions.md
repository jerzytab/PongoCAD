# ADR 0012: Wymiary

## Status
Przyjęta — etap 7, część trzecia (7c).

## Kontekst
Wymiar to kilka linii, groty i tekst, ale na rysunku ma być jednym obiektem,
który sam liczy wartość i daje się przestawić. AutoCAD zapisuje w DXF i punkty,
i gotowy obrazek w bloku `*D`.

## Decyzja
1. **Jeden typ `Dimension`** na końcu `EntityGeometry`, z rodzajem: liniowy,
   normalny, promień, średnica, kąt. Pamięta tylko zmierzone punkty, położenie
   linii i tekst wpisany ręcznie. Linie, groty i tekst wylicza `parts()`;
   z niej korzystają rysowanie, wskazywanie, rozbicie i eksport.
2. **Tekst przesuwa się wzdłuż linii wymiarowej** (`textShift`, liczone od środka
   w stronę drugiego punktu), więc obrót, lustro i przestawienie linii go nie gubią.
3. **Styl jest tabelą w `Document`**, a wymiar ma jego kopię. Dzięki temu
   geometria nie potrzebuje dokumentu. `Document` pilnuje, żeby kopie były równe
   tabeli: przy dodaniu obiektu i przy zmianie stylów. Zmienia je jedno polecenie
   `SetDimensionStylesCommand`. Domyślny styl to ISO-25 z `acadiso.dwt`.
4. **Układ jak ISO-25**: tekst nad linią i wzdłuż niej, czytany od dołu lub
   z lewej. Gdy brakuje miejsca, na zewnątrz wychodzą groty, a potem tekst.
5. **Kąt** zapisujemy jako wierzchołek i dwa punkty; położenie łuku mówi, którą
   stronę mierzyć. Wymiar z dwóch linii sprowadza do tego `betweenLines()`.
6. `.mcad` ma `schema_version` 4 (`dimension_styles`, obiekt `dimension`).
   Starsze pliki dostają styl ISO-25.
7. **DXF**: zapisujemy DIMENSION razem z blokiem `*D`. Do gotowego pliku adapter
   dopisuje nazwę podklasy wymiaru z trzech punktów i usuwa z DIMSTYLE grupy
   340/341, w które libdxfrw wpisuje nazwy zamiast uchwytów.

## Konsekwencje
- Wymiar nie jest skojarzony z obiektem: zmiana samego obiektu go nie poprawi,
  trzeba przesunąć uchwyt albo wybrać do edycji oba.
- Z importu przepadają: tekst odsunięty w bok od linii, linie pomocnicze
  pochylone, tolerancje i zmiany stylu zrobione dla jednego wymiaru.
  Wymiary współrzędnych są pomijane i liczone w raporcie.
- Groty to strzałka albo kreska ukośna; inne bloki grotów stają się strzałką.
- Tekst wymiaru, jak każdy, ma krój Arial do czasu stylów tekstu.
