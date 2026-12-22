# ADR 0062: Odnośniki zewnętrzne

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Projekt rysuje się zwykle na podkładzie, na przykład na mapie zasadniczej z innego pliku.
Wklejenie mapy powiększa rysunek, miesza warstwy i nie pokaże późniejszych zmian mapy.

## Decyzja

1. **Podkład to blok ze ścieżką pliku** (`BlockTraits::file`). Rysowanie, przyciąganie, skala,
   obrót, układy i wydruk działają bez osobnego kodu.
2. **W pliku `.mcad` jest tylko ścieżka**, pełna i względna (schemat 30). Najpierw szukamy pliku
   obok rysunku, więc projekt można przenieść razem z podkładami.
3. **Warstwy podkładu** są w tabeli jako „mapa|DROGI”. Można je wyłączać i zmieniać im kolor,
   a ustawienia zostają po odświeżeniu. Nie mogą być bieżące, zmieniać nazwy ani być usuwane.
4. **Style i bloki podkładu** zostają w jego środku i nie mieszają się z tymi z rysunku.
5. **Podkład trafia na spód**, domyślnie na zablokowaną warstwę „Podkład”. Nie da się go wtedy
   zaznaczyć ani przesunąć, ale przyciąganie działa. Zawartości nie zmienia żadne polecenie.
6. **Brak pliku:** komunikat przy otwieraniu, napis w rysunku i stan w oknie ODNOŚNIKI. Zapis nie
   gubi powiązania. Nieudane odświeżenie zostawia to, co było wczytane.
7. **Podkład w podkładzie** też się wczytuje. Koło plików zostaje przerwane i zgłoszone.
8. **DXF** dostaje podkład na stałe, jako blok z warstwami „mapa$0$DROGI”, jak przy wiązaniu
   w AutoCADzie.
9. **Duże bloki** (od 500 obiektów) mają indeks przestrzenny, żeby kursor i powiększenia nie
   przeglądały za każdym razem całej mapy.

## Konsekwencje

- Zmiany pliku widać po ponownym otwarciu rysunku albo po Odśwież, nie od razu.
- Nowy kolor warstwy w pliku podkładu nie zmieni koloru ustawionego już w rysunku.
- Otwarcie rysunku czyta pliki z zapisanych w nim ścieżek, także z sieci.
- Odnośniki z plików DXF z AutoCADa nie są jeszcze rozpoznawane.
- Drugi etap: przycinanie podkładu i zapis odnośnika w DXF.
