# ADR 0013: Kreskowanie

## Status
Przyjęta — etap 7, część czwarta (7d).

## Kontekst
Przekrój ma być zakreskowany po jednym kliknięciu w jego wnętrze, także gdy
kontur tworzą osobne, przecinające się linie i łuki. Pliki z AutoCAD-a mają
własne wzory, których nie wolno zgubić.

## Decyzja
1. **`Hatch` to pętle, wzór, skala, kąt i początek.** Pętle są zamkniętymi
   poliliniami z łukami, a wnętrze wyznacza reguła parzystości: pętla w pętli to
   otwór. Elipsę w konturze zastępuje łańcuch łuków.
2. **Wzór to rodziny linii jak w pliku `.pat`** i jest zapisany w obiekcie, nie
   tylko z nazwy. Brak linii oznacza wypełnienie jednolite. Program ma 16 wzorów
   w milimetrach.
3. **Linie wzoru liczy `patternLines()`** z podanego okna i z limitem. Korzystają
   z niej rysowanie, wskazywanie i rozbicie. Gdy linie są gęściej niż co 2 piksele,
   rysujemy równy odcień.
4. **Kontur znajduje `RegionFinder`**: tnie krzywe w miejscach styku, buduje graf
   i obchodzi jego ściany. Zwisające końce i mostki nie przeszkadzają.
   `HatchBoundary` szuka najpierw blisko punktu i poszerza okolicę tylko wtedy,
   gdy obszar z niej wychodzi; wynik jest taki sam jak dla całego rysunku.
5. **KRESKOWANIE** wypełnia obszar wokół punktu bez obiektów w środku (jak
   HPISLANDDETECTION = 1) i omija teksty. Kreskowania, punkty i wymiary nie
   są granicami. Wzór zbyt gęsty lub zbyt rzadki jest odrzucany z podpowiedzią.
6. Kreskowania są rysowane pod resztą rysunku, a przy wskazywaniu ustępują
   innym obiektom. Lustro odbija kontur, ale nie wzór (jak MIRRHATCH = 0).
7. `.mcad` ma `schema_version` 5. Starsze pliki czytają się bez zmian.
8. **DXF**: libdxfrw nie czyta linii wzoru i nie zapisuje ich ani konturów
   z polilinii. Adapter czyta je wprost z pliku i dopisuje po zapisie.

## Konsekwencje
- Kreskowanie nie jest skojarzone z konturem: po jego zmianie trzeba przesunąć
  uchwyty albo zakreskować od nowa.
- Kontur musi się domykać z dokładnością do 0,000001; nie ma tolerancji przerw.
- Z importu DXF są pomijane i liczone w raporcie kontury ze splajnami. Gradient
  staje się wypełnieniem jednolitym.
- Nie ma wczytywania plików `.pat`, polecenia GRADIENT ani EDKRESK (wzór, skalę
  i kąt zmienia panel Właściwości).
