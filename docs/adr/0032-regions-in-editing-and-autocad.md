# ADR 0032: Regiony w edycji i w plikach AutoCAD-a

## Status
Przyjęta. Zmienia punkty 6 i 7 oraz konsekwencje [ADR 0031](0031-regions.md).

## Kontekst
Pierwsza wersja regionów nie czytała regionów z AutoCAD-a, a własne zapisywała w DXF jako
polilinie. Nie dało się też nimi ciąć ani ich odsuwać, a w RÓŻNICY obiekty do odjęcia
wskazywało się pojedynczo.

## Decyzja
1. **DXF zawiera prawdziwe REGION.** AutoCAD trzyma je jako model brzegowy ACIS. Czytamy
   tekst (SAT, DXF 2000-2010) i zapis binarny (SAB, od 2013), piszemy SAT 7.0. Znaczenie
   wskaźnika rozpoznajemy po typie rekordu, na który wskazuje, więc pola dodane w innych
   wersjach nie przeszkadzają.
2. **Wzorcem są pliki z AutoCAD-a 2027** (`tests/io/dxf/data`) z polami i obwodami, które
   sam podaje. Zapis sprawdzono, otwierając nasze pliki w AutoCAD-zie.
3. **Elipsy i splajny w regionie** zastępują łuki odległe od krzywej najwyżej o jedną
   dziesięciomilionową jej wielkości. Kreskowanie zostaje przy rzadszych. Końce takich
   łuków nie są punktami przyciągania.
4. **`Region::offset()`** dodaje lub odejmuje pasy zakreślone przez krawędzie. Narożniki linii
   zostają ostre, inne się zaokrąglają. Części mogą się połączyć, rozpaść albo zniknąć.
5. **Drugie zaznaczenie**: narzędzie, które po `start()` zwraca `wantsMoreObjects()`, dostaje
   kolejny zbiór wybrany tak jak pierwszy, także oknem.
6. **`.mcad` ma najniższą wersję, która mieści rysunek** (od 14): 15 dopiero z gradientem,
   16 z regionem.
7. **DXF powstaje obok starego pliku i dopiero go zastępuje.** `copy_file()` z biblioteki
   dostarczanej z Qt nie umie nadpisywać, więc ponowny zapis się nie udawał.

## Konsekwencje
- Programy, które nie znają REGION, pominą go; wcześniej widziały polilinie.
- Pomijamy regiony nierównoległe do płaszczyzny XY i te z krzywymi zapisanymi
  przez odwołanie. Raport z importu je liczy.
- Region można odsunąć i nim ciąć, ale jego samego nie da się przyciąć: musi być zamknięty.
- Rysunku z regionem starsza wersja programu nadal nie otworzy.
