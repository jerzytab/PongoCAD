# ADR 0056: Teksty i symbole w rodzajach linii oraz znaki liniowe

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Mapa zasadnicza ma obok znaków punktowych ([ADR 0054](0054-bdot500-point-signs.md)) przewody
z literą w linii, ogrodzenia z kropkami, linie napowietrzne z grotami i obszary z wypełnieniem.
Rodzaj linii był dotąd samą listą kresek i odstępów, a Biblioteka umiała tylko wstawiać bloki.

## Decyzja

1. **Rodzaj linii ma znaczki.** Każdy leży w stałym miejscu wzoru i jest tekstem albo zbiorem
   kresek, pustych lub wypełnionych. Obiekt nadal jest zwykłą linią: wydłużenie jej dorysowuje
   znaczki, a pogrubienie, warstwa i skala działają jak dotąd.
2. **Wzór ze znaczkami biegnie przez całą polilinię**, a nie od nowa na każdym odcinku. Wyjątkiem
   są linie napowietrzne: groty odmierza się od obu końców przęsła do jego środka.
3. **Teksty w linii czyta się zawsze od dołu albo z prawej**, symbole trzymają się swojej strony.
4. **Znak liniowy lub powierzchniowy to blok, który jest wzorem.** Blok ma nową cechę: symbol,
   linia, obszar albo obszar obrócony według pierwszego boku. Dzięki temu format paczki się nie
   zmienia, a miniatury i spis Marketplace działają tak samo.
5. **Kliknięcie wzoru w Bibliotece rysuje**, zamiast wstawiać. Narzędzie prosi o punkty i tworzy
   zwykłe obiekty: polilinie o wyglądzie wzoru, równoległe krawędzie, kreskowanie związane
   z obrysem i to, co stoi w środku. Rysuje jeden znak za drugim, aż do Enter lub Esc.
6. **DXF.** Teksty zapisujemy jak AutoCAD, w definicji rodzaju linii. Symbole AutoCAD bierze tylko
   z osobnych plików kształtów `.shx`, więc zapisujemy je jako małe bloki `MCAD_ZNAK_…` wzdłuż
   linii. Cały wzór jest też w danych dodatkowych rodzaju linii, a MicroCAD przy odczycie pomija
   te bloki. AutoCAD przyjmuje najwyżej 12 kresek we wzorze, więc z dłuższego zapisujemy
   powtarzający się fragment, a opisy też jako bloki.
7. **Schemat pliku `.mcad` 27**, tylko gdy rysunek ma znaczki albo wzory znaków. Inne rysunki
   otworzy też starsza wersja.
8. **Skrypty** dostały `define_linetype()`, własne wzory kreskowania i rodzaj znaku w
   `define_block()`. Paczkę BDOT500 rysuje `docs/paczki/bdot500_liniowe.py`.

## Konsekwencje

- Opis w linii jest stały dla rodzaju linii. Własny, na przykład „w100”, daje
  [ADR 0057](0057-own-text-in-line.md).
- Rodzaj znaku ustawia tylko skrypt, nie okno „Definicja bloku”.
- Skarpy, wał i grobla, które potrzebują dwóch różnych krawędzi, doszły w
  [ADR 0058](0058-slopes-between-edges.md). Poza paczką zostały znaki, które zależą od sąsiednich
  obiektów (brama, furtka), i wiata, bo ma kwadraty w narożnikach.
- Równoległe krawędzie, na przykład ekranu akustycznego, są osobnymi obiektami i po zmianie linii
  trzeba je poprawić razem z nią.
- W innym programie po wydłużeniu linii z DXF symbole się nie dorysują.
