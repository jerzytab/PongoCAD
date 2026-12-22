# ADR 0021: Atrybuty bloków

## Status
Przyjęta.

## Kontekst
Metka pomieszczenia czy tabliczka rysunkowa to ten sam blok z innym opisem w każdym
wstawieniu. AutoCAD robi to atrybutami: ATTDEF w bloku i ATTRIB przy INSERT.
libdxfrw nie zna żadnego z nich.

## Decyzja
1. **Definicja to `geo::Text` z polem `attribute`** (pytanie, wartość domyślna, ukryty).
   Treścią tekstu jest nazwa atrybutu, więc rysowanie, uchwyty, style i edycja
   działają bez zmian.
2. **Wartości są we wstawieniu** (`Insert::attributes`, po nazwie). Brak wartości oznacza
   domyślną. `partsOf` zamienia definicje na zwykłe teksty z wartością; puste
   i ukryte pomija. ROZBIJ też daje zwykłe teksty.
3. **DEFATR** pyta o nazwę, pytanie i wartość domyślną, potem działa jak TEKST. **WSTAW**
   pyta o wartości po wskazaniu punktu. Panel Właściwości zmienia wartości każdego
   wstawienia oraz samą definicję.
4. **W DXF atrybut przechodzi przez libdxfrw jako TEXT** z nazwą, pytaniem i wartością
   spakowanymi w treści (`DxfAttributes`). Plik jest przerabiany przed odczytem i po
   zapisie. Dzięki temu libdxfrw nadal tłumaczy strony kodowe i nadaje uchwyty.
5. **Format `.mcad` ma wersję 10.** Starsze pliki nie mają atrybutów.

## Konsekwencje
- Wartość stoi tam, gdzie definicja. ATTRIB przesunięty lub sformatowany w AutoCAD-zie
  osobno wraca na miejsce z definicji.
- Atrybut stały (constant) wczytuje się jako zwykły tekst. Znaczniki „weryfikuj”
  i „wstępnie ustawiony” są pomijane.
- Wartości mają jeden wiersz. Atrybuty o tej samej nazwie w jednym bloku mają wspólną
  wartość.
- ATTRIB bez definicji w bloku jest pomijany, a raport importu go wymienia.
- O wartości bloków zagnieżdżonych WSTAW nie pyta; zmienia się je w edytorze bloku.
- Atrybutów z binarnego DXF nie czytamy.
