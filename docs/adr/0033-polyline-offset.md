# ADR 0033: Odsunięcie polilinii

## Status
Przyjęta.

## Kontekst
ODSUNIĘCIE przesuwało cięciwy boków polilinii i zostawiało stare wybrzuszenia. Dla boków
prostych to działało, dopóki żaden nie znikał. Z łukami kształt wychodził zły.

## Decyzja
1. **Wzorcem jest AutoCAD 2027.** Test `test_polyline_offset.cpp` zawiera 33 jego przypadki,
   także z ciasnymi łukami, przewężeniami i poliliniami krzyżującymi same siebie.
2. **Łuk zostaje łukiem o tym samym środku**, ze zmienionym promieniem. Gdy promień spada do
   zera, łuk znika.
3. **Sąsiedzi się spotykają**: skracają się albo wydłużają do przecięcia. Jeśli nigdy się nie
   przetną, narożnik omija łuk o promieniu równym odległości.
4. **Zostaje to, co nie leży za blisko.** Wynik dzielimy na odcinki w miejscach przecięć
   (`PlanarGraph`, wspólny z regionami i kreskowaniem). Odpadają odcinki bliższe polilinii niż
   zadana odległość oraz leżące w szpicu wydłużonego narożnika. Dlatego wynik może mieć
   kilka części albo żadnej.
5. **Niezależne sprawdzenie**: dla boków prostych wynik musi być taki sam jak z `Region::offset()`.

## Konsekwencje
- `offsetGeometry()` nie obsługuje już polilinii, robi to `offsetObject()`.
- Czas rośnie z kwadratem liczby boków, więc podgląd liczy się raz dla każdej strony.
- Zmienna OFFSETGAPTYPE nie istnieje; działamy tak, jak AutoCAD przy wartości 0.
