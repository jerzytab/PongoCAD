# ADR 0015: Style tekstu

## Status
Przyjęta — etap 7, część szósta (7f).

## Kontekst
Do tej pory każdy tekst miał krój Arial, a jego szerokość wynikała z jednej
wbudowanej tabeli (ADR 0010). Style mają dać inne czcionki, ale rysunek ma
zajmować tyle samo miejsca na każdym komputerze, także bez danej czcionki.

## Decyzja
1. **Styl** (`TextStyle`) to nazwa, czcionka, stała wysokość, współczynnik
   szerokości i pochylenie. Tabela stylów żyje w `Document`, a tekst ma kopię
   swojego stylu, tak jak wymiary (ADR 0012). Zmienia ją `SetTextStylesCommand`.
2. **Tekst może mieć własną szerokość i pochylenie** (`std::optional`). Puste
   znaczy „jak w stylu”, więc zmiana stylu je obejmuje, a własne zostają. Wybranie
   innego stylu kasuje własne wartości. AutoCAD zmienia stylem tylko czcionkę
   istniejących tekstów TEKST; u nas szerokość i pochylenie też idą za stylem.
3. **Stała wysokość** dotyczy nowych tekstów (nie ma o nią pytania) i wymiarów,
   których styl używa tego stylu tekstu; skala wymiaru jej wtedy nie zmienia.
4. **Każda typowa czcionka ma tabelę szerokości** w `FontWidths.hpp`, zmierzoną raz.
   Są tam same liczby, żadnych plików czcionek. Pozostałe czcionki dostają
   szerokości Ariala. Rysowanie (`GlyphPainter`) dopasowuje litery do tej szerokości,
   więc brak czcionki zmienia kształt liter, a nie rozmiar napisu.
5. **Styl wymiaru wskazuje styl tekstu.**
6. `.mcad` ma `schema_version` 7. Starsze pliki dostają styl Standard.
7. **DXF**: tabela STYLE podaje plik czcionki, więc adapter zamienia pliki na nazwy
   czcionek i z powrotem. Dla TrueType dopisuje nazwę w danych aplikacji ACAD,
   a do DIMSTYLE uchwyt stylu tekstu (grupa 340). Własna szerokość i pochylenie
   MTEXT to kody `\W` i `\Q` na początku treści.

## Konsekwencje
- Pogrubienie i kursywa czcionki nie są obsługiwane; z importu przepadają.
- Nieznane czcionki `.shx` stają się Simplex, tak jak brakujące w AutoCAD-zie.
  `isocp.shx` staje się ISOCPEUR, bo ma te same litery i dodatkowo polskie.
- Formatowanie części MTEXT nadal przepada; liczą się tylko kody na początku.
- Stylów nie da się usunąć ani przemianować.
