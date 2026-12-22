# ADR 0020: Edytor i zarządzanie blokami

## Status
Przyjęta.

## Kontekst
Blok trzeba poprawić po utworzeniu, a wszystkie jego wstawienia mają się zmienić
razem. Wstawienie bywa obrócone, odbite i nierówno skalowane, więc edycja wprost
na rysunku wymagałaby odwracania przekształceń, których nie każdy obiekt przetrwa.

## Decyzja
1. **Zawartość bloku otwiera się jako osobny `Document`** (`blockContents`) z punktem
   bazowym w 0,0 i tabelami rysunku. Na czas edycji zajmuje w `MainWindow` miejsce
   `document_` i `undoStack_`, więc działają wszystkie narzędzia, a rysunek czeka
   nietknięty w `blockEdit_`.
2. **Zapis to jedno polecenie na rysunku** (`applyBlockContents`): blok, nowe warstwy,
   style i inne bloki. Jedno COFNIJ odwraca całą edycję.
3. **Blok i bloki, które go zawierają, znikają w edytorze z listy**, żeby nie dało się
   wstawić bloku w niego samego. Zapis i tak to sprawdza.
4. **ZAPISZ w trakcie edycji** wpisuje blok do rysunku i zapisuje cały rysunek. Nowy
   rysunek, otwieranie i zamykanie programu pytają najpierw o zmiany w bloku.
5. **Usunąć można tylko blok nieużywany.** Zmiana nazwy obejmuje wstawienia, także
   w innych blokach.

## Konsekwencje
- W edytorze nie widać reszty rysunku.
- Nie można edytować dwóch bloków naraz ani wejść z edytora w blok wewnętrzny.
- Automatyczna kopia zapisuje rysunek bez zmian niezapisanych jeszcze w bloku.
- Warstwa usunięta w edytorze zostaje w rysunku, bo mogą z niej korzystać inne obiekty.
