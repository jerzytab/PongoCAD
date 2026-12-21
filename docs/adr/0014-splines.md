# ADR 0014: Splajny

## Status
Przyjęta — etap 7, część piąta (7e).

## Kontekst
Splajn jest potrzebny do linii urwania i swobodnych profili. Pliki DXF mają
dowolne krzywe NURBS, które trzeba pokazać i oddać bez zmiany kształtu.

## Decyzja
1. **`Spline` to krzywa NURBS jak w DXF**: stopień, wierzchołki sterujące, węzły
   i ewentualne wagi. Punkty dopasowania są dodatkiem: gdy są, to one są uchwytami,
   a po przesunięciu krzywa jest liczona od nowa.
2. **Przez punkty** prowadzi krzywa trzeciego stopnia o ciągłej krzywiźnie, ze
   swobodnymi końcami albo zamknięta bez załamania; węzły według długości cięciw.
3. **Fragment krzywej (`part()`) jest dokładny**: powstaje przez wstawianie węzłów.
   PRZETNIJ i PRZERWIJ dają więc splajny, a nie łamane. Fragment ma wierzchołki
   sterujące, bez punktów dopasowania. Wybór tego, co zostaje po cięciu, jest
   wspólny dla splajnów i pozostałych obiektów.
4. **Przecięcia** wyznacza zmiana znaku na próbkach i bisekcja, a dla dwóch
   splajnów metoda Newtona.
5. **Kontur kreskowania** zastępuje splajn łańcuchem łuków. Końce innych obiektów
   leżące na splajnie lub elipsie stają się jego wierzchołkami. Inaczej linia
   ucięta na splajnie nie domykałaby konturu.
6. `.mcad` ma `schema_version` 6. Starsze pliki czytają się bez zmian.
7. **DXF**: punkty dopasowania dopisuje adapter, bo libdxfrw ich nie zapisuje.
   Przy imporcie zostają tylko wtedy, gdy dają dokładnie tę samą krzywą. Splajny
   w konturach kreskowań adapter czyta wprost z pliku.

## Konsekwencje
- Splajnu nie da się wydłużyć, odsunąć, połączyć ani zaokrąglić.
- Nie ma stycznych na końcach, tolerancji dopasowania ani polecenia EDSPLAJN.
- Zwykłe zetknięcie (styczność) bez przecięcia nie jest wykrywane jako przecięcie.
