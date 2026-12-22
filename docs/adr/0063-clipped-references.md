# ADR 0063: Przycinanie podkładu i odnośniki w DXF

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Mapa bywa dużo większa niż teren projektu, a jej reszta przeszkadza na ekranie i na wydruku.
Druga sprawa to wymiana z AutoCADem, który podpina tylko pliki DWG. Pliku DXF jako odnośnika
nie wczytuje (sprawdzone w wersji 2027), a my nie czytamy DWG.

## Decyzja

1. **Granica należy do wstawienia** (`Insert::clip`) i jest zapisana we współrzędnych bloku.
   Dlatego przesunięcie, obrót, skala i odbicie nie wymagają osobnego kodu, a to samo polecenie
   przycina zwykłe bloki.
2. **PRZYTNIJODNOŚNIK (XC)** bierze jedyny podkład bez pytania. Granicą jest prostokąt, wielobok
   albo narysowana polilinia, okrąg lub elipsa. Można ją wyłączyć, włączyć, usunąć i narysować
   od nowa, także na zablokowanej warstwie.
3. **Ukryta część nie istnieje dla kursora.** Nie da się jej zaznaczyć ani do niej przyciągnąć.
   Rysowanie i wydruk ucinają obiekty dokładnie na granicy. Przycięcia w przyciętym bloku
   działają razem.
4. **Plik `.mcad`** ma schemat 31, ale tylko wtedy, gdy coś jest przycięte.
5. **DXF** zapisuje granicę jako `SPATIAL_FILTER`, tak jak AutoCAD, i tak ją odczytuje.
6. **Odnośnik do DWG** z pliku DXF zostaje odnośnikiem. Czytamy plik `.dxf` albo `.mcad` o tej
   samej nazwie z tego samego folderu, a przy zapisie do DXF wraca ścieżka do DWG.
   Rodzaje linii „mapa|OSIE” dostają przy odczycie nazwę „mapa$0$OSIE”, bo bez swojego odnośnika
   AutoCAD odrzuciłby plik.
7. **Podkłady `.mcad` i `.dxf`** trafiają do DXF na stałe jako bloki, bo AutoCAD i tak by ich
   nie wczytał.

## Konsekwencje

- Granica ma tylko proste boki. Łuki są zamieniane na krótkie odcinki.
- Przycięcia odwróconego (ukryty środek) nie da się u nas narysować, ale to z AutoCADa jest
  odczytywane, bo w pliku jest zwykłym wielobokiem ze szczeliną.
- ROZBIJ na przyciętym bloku daje całą jego zawartość.
- Kreskowanie w pobliżu granicy może uwzględnić ukryty koniec przeciętej linii.
