# ADR 0016: Bloki

## Status
Przyjęta — etap 8, część pierwsza (8a).

## Kontekst
Blok to nazwana grupa obiektów wstawiana wiele razy. Zmiana definicji ma zmienić
wszystkie wstawienia, a operacje na geometrii (zasięg, wybór, przesuwanie) nie
mają dostępu do `Document`.

## Decyzja
1. **Definicja jest niezmienna i współdzielona.** `BlockDefinition` (nazwa, punkt
   bazowy, obiekty) żyje w `std::shared_ptr<const …>`. Wstawienie (`Insert`) to
   kolejny rodzaj `EntityGeometry`: wskaźnik na definicję, położenie, skala X i Y,
   obrót. Dzięki temu geometria nadal nie zna dokumentu.
2. **Tabela bloków w `Document`** pilnuje, żeby wstawienia miały definicję z tabeli,
   tak jak style (ADR 0012, 0015). Zmiana definicji lub stylu tekstu tworzy nowe
   definicje i podmienia wskaźniki, także w blokach zagnieżdżonych. Tabela jest
   ułożona tak, że blok stoi po tych, które zawiera. Zmienia ją `DefineBlockCommand`.
3. **`partsOf()`** daje to, co wstawienie rysuje: zwykłe obiekty we współrzędnych
   rysunku. Korzystają z niej rysowanie, wybór, OSNAP, PRZETNIJ/WYDŁUŻ (krawędzie)
   i KRESKOWANIE (granice), więc żadne z nich nie zna przekształceń bloku.
4. **Wygląd jak w AutoCAD-zie:** obiekty z warstwy „0” biorą warstwę wstawienia,
   a kolor „JakBlok” jego kolor.
5. **Nierówne skale X i Y** zamieniają okręgi i łuki w elipsy, a łuki polilinii
   w łańcuchy łuków. Wymiar w przeskalowanym bloku pokazuje wartość z definicji.
6. **ROZBIJ** oddaje obiekty z ich własnymi warstwami i kolorami, a zagnieżdżone
   bloki w całości.
7. Blok nie może zawierać samego siebie, a definicja rysująca ponad milion obiektów
   lub zagnieżdżona głębiej niż 64 razy jest odrzucana. Chroni to przed plikami,
   w których kilka linii rozwija się w miliardy obiektów.
8. `.mcad` ma `schema_version` 8 (`blocks`, obiekt `insert`, kolor `byblock`).
9. **DXF:** czytamy i piszemy BLOCK/INSERT. Szyk w INSERT staje się osobnymi
   wstawieniami. Bloki `*D…` (rysunki wymiarów) i arkusze pomijamy.

## Konsekwencje
- Atrybuty bloków nie są obsługiwane; import podaje w raporcie, ile ich pominął.
- Teksty w odbitym bloku pozostają czytelne (jak MIRRTEXT = 0), AutoCAD je odbija.
- „JakBlok” działa tylko dla koloru; z DXF rodzaj i szerokość linii „ByBlock”
  stają się „JakWarstwa”.
- Wzór kreskowania przy nierównych skalach nie jest pochylany.
- Definicji nie da się usunąć, przemianować ani edytować w miejscu. Zmienia się ją
  przez ROZBIJ i ponowny BLOK pod tą samą nazwą.
