# ADR 0028: Zmiana nazw i usuwanie stylów

## Status
Przyjęta.

## Kontekst
Obiekt trzyma kopię swojego stylu i jest z tabelą stylów połączony nazwą. Styl
nieznany tabeli jest do niej dopisywany. Sama zmiana nazwy w tabeli odczepiałaby więc
obiekty i przywracała stary styl, a usunięty styl wracałby z pierwszym obiektem, który go ma.

## Decyzja
1. **Zmiana tabeli niesie listę nazw** (`StyleRenames`: stara, nowa). `Document::set…Styles`
   najpierw przemianowuje kopie w obiektach, blokach i stylach wymiarów i tabel, potem
   dopasowuje je do tabeli. Wszystkie nazwy zmieniają się naraz, więc dwa style mogą się
   zamienić. Cofnięcie używa listy odwróconej.
2. **Usunąć można tylko styl nieużywany.** `Document::is…StyleUsed` sprawdza obiekty,
   definicje bloków i style, które korzystają ze stylu tekstu. Nie da się usunąć ostatniego.
3. **Style tekstu i tabel „Standard” są stałe**, tak jak w AutoCAD-zie: wymaga ich DXF.
   „ISO-25” można przemianować i usunąć.
4. **Okna stylów mają wspólny pasek** (`StyleBar`) i wspólną logikę (`StyleTableEdit`).
   Zmiany z okna to jeden krok cofania.
5. **W edytorze bloku nazwy są zablokowane**: jest tam tylko część rysunku.

## Konsekwencje
- Wklejenie obiektu skopiowanego przed zmianą nazwy dopisze styl pod starą nazwą.
- Styl używany tylko w nieużywanym bloku da się usunąć po usunięciu tego bloku.
- Nie ma zastępowania stylu innym przy usuwaniu. Obiekty przepina się wcześniej
  w panelu właściwości.
