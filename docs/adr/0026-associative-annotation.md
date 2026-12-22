# ADR 0026: Zespolone wymiary i kreskowania

## Status
Przyjęta.

## Kontekst
Wymiar i kreskowanie trzymały tylko kopie punktów. Po zmianie obiektu zostawały na
starym miejscu i trzeba było rysować je od nowa.

## Decyzja
1. **`Entity::links`** mówi, za czym idzie obiekt. Wymiar ma do trzech kotwic: obiekt
   i miejsce na nim (koniec, środek, wierzchołek, kwadrant, przecięcie dwóch obiektów,
   punkt w bloku, ramię kąta). Kreskowanie ma listę obiektów, które je ograniczają.
2. **Kotwice znajduje geometria** (`linksOf()`), nie narzędzie: szuka obiektów pod punktami
   wymiaru i wzdłuż konturu. Tak samo wiążą się kopie między sobą (KOPIUJ, SZYK,
   schowek) i obiekty wczytane z DXF.
3. **Zmiany śledzi `UndoStack`.** Dokument notuje dotknięte obiekty, `followers()` liczy
   nowy stan wymiarów i kreskowań, a poprawka trafia do tego samego kroku cofania.
   Żadne polecenie nie musi o tym wiedzieć.
4. **Przecięty lub zaokrąglony obiekt zachowuje identyfikator** (`NewEntitySpec::keeps`).
   Odcięty koniec i części rozbitego obiektu są odnajdywane po położeniu.
5. **Kreskowanie wybiera obszar po wspólnym konturze** z poprzednim, więc przy przesuwaniu
   ściany zostaje po swojej stronie. Gdy obszar się otworzy, wiązanie znika,
   a kreskowanie zostaje.
6. **Zerwanie wiązania**: przesunięcie samego wymiaru lub kreskowania albo właściwość
   „Zespolony” = Nie. „Tak” wiąże ponownie z tym, na czym obiekt leży.
7. **Format `.mcad` ma wersję 14** (`links`). W DXF jest tylko znacznik w danych
   aplikacji MICROCAD, a wiązania odtwarza geometria.

## Konsekwencje
- Obiekty z plików `.mcad` w wersji 13 i starszych są niezespolone, dopóki użytkownik nie włączy
  właściwości.
- Punkt wymiaru leżący gdzieś na linii, poza miejscami z punktu 1, nie jest wiązany.
- AutoCAD nie widzi naszych wiązań. Z jego plików wiążemy kreskowania zespolone (grupa 71),
  a wymiarów (DIMASSOC) nie.
- Podgląd w trakcie przeciągania liczy wynik na małej kopii rysunku (`followersOf()`), dla najwyżej
  200 wymiarów i kreskowań. Reszta poprawia się po zatwierdzeniu.
- Linie odniesienia i zmiana definicji bloku nie są objęte.
