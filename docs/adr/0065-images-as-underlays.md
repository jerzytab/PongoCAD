# ADR 0065: Obrazy jako podkład

## Status

Przyjęta.

## Kontekst

Mapa do celów projektowych, ortofoto albo stary rysunek często istnieje tylko jako skan. Trzeba
go położyć pod rysunkiem w prawdziwej skali i rysować na nim, a potem wydrukować i oddać razem
z plikiem DXF. Skany bywają duże: arkusz A0 w 300 dpi ma ponad 100 milionów pikseli.

## Decyzja

1. **Obraz jest obiektem** (`RasterImage` w `EntityGeometry`): plik, rozmiar w pikselach, lewy
   dolny narożnik i dwa boki. Dwa wektory boków wystarczają na skalę, obrót, odbicie i bloki
   o różnej skali w obu osiach. Rysunek trzyma tylko ścieżkę, nigdy piksele.
2. **Położenie**: ze współrzędnych z pliku obok (`.tfw`, `.jgw`, `.pgw`, `.wld`), z pól GeoTIFF
   albo punkt, szerokość i obrót od użytkownika. DOPASUJOBRAZ przesuwa, obraca i skaluje obraz
   dwiema parami punktów, bez zmiany proporcji.
3. **Obrazy leżą na spodzie** i łapie się je tylko za ramkę, żeby nie przeszkadzały. Trafiają na
   zablokowaną warstwę „Podkład”. DOPASUJOBRAZ i PRZYTNIJOBRAZ mimo to działają, tak jak
   PRZYTNIJODNOŚNIK.
4. **Rysowanie**: `ImageStore` trzyma pomniejszony przegląd i dokładny wycinek tego, co widać.
   Czyta w tle i ma ograniczoną pamięć. Wydruk czyta od razu, najwyżej w 300 dpi.
5. **Czytanie plików**: w Windowsie przez WIC, bo Qt nie zna TIFF bez dodatkowej wtyczki, a WIC
   umie wczytać sam wycinek. Na innych systemach przez Qt.
6. **Przycięcie** ma współrzędne 0–1 obrazu, więc przeżywa zmianę pliku na dokładniejszy skan.
7. **Pliki**: `.mcad` ma schemat 33 tylko z obrazami i pamięta też ścieżkę względną. W DXF są
   IMAGE, IMAGEDEF i klasy, które AutoCAD wymaga; brakujące grupy dopisuje `DxfImages`.

## Konsekwencje

- Rysunek trzeba przekazywać razem z obrazami. Brak pliku widać jako ramkę z nazwą.
- Obraz nie jest dodatkowo wyciszany przez zablokowaną warstwę: ma własne przyciemnienie.
- Wydruk monochromatyczny zostawia obrazy w kolorze, jak AutoCAD.
- Dopasowanie nie prostuje skanu zniekształconego: do tego trzeba więcej punktów.
- libdxfrw gubi numer pierwszego obiektu bloku. Uzupełnia go `firstHandlesOfBlocks`, co naprawia
  także przycięcie odnośnika, od którego zaczyna się blok.
