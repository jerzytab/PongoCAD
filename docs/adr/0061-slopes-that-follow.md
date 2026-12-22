# ADR 0061: Kreski skarpy idące za krawędziami

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Po zmianie krawędzi kreski skarpy ([ADR 0058](0058-slopes-between-edges.md)) zostawały na starym
miejscu i trzeba było rysować je od nowa. Wymiary i kreskowania idą za obiektami od
[ADR 0026](0026-associative-annotation.md).

## Decyzja

1. **Ten sam mechanizm.** `Links::slope` pamięta górną i dolną krawędź. Po każdej zmianie
   `followers()` liczy kreski od nowa, w tym samym kroku cofania. Podgląd przy przeciąganiu
   działa tak samo jak dla wymiarów.
2. **Krawędzie znajduje geometria:** to dwa obiekty, między którymi wyszłyby dokładnie te same
   kreski. Tak wiążą się nowe skarpy, kopie i skarpy z DXF.
3. **Blok zachowuje nazwę**, zmienia się jego zawartość. Gdy używa go też kopia, zmieniona skarpa
   dostaje nowy blok, a kopia zostaje taka, jaka była.
4. **Zerwanie wiązania:** przesunięcie samych kresek, usunięcie krawędzi albo właściwość
   „Zespolony” = Nie. Kreski zostają w rysunku.
5. **Brak miejsca na kreski** nie zrywa wiązania. Zostają poprzednie, a następna zmiana krawędzi
   rysuje je znowu.

## Konsekwencje

- Schemat pliku się nie zmienia. Starsza wersja otworzy rysunek, ale pominie powiązanie.
- Skarpy narysowane wcześniej są niezespolone, dopóki użytkownik nie włączy właściwości „Zespolony”.
- Zmiany zrobione ręcznie w bloku skarpy znikają przy następnej zmianie krawędzi.
- Gdy krawędź zostanie przecięta, kreski idą za częścią, która zachowała identyfikator.
- W DXF rozpoznajemy skarpę po nazwie bloku, więc po zmianie nazwy nie zwiąże się sama.
