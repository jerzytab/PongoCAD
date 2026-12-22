# ADR 0038: Kolejność wyświetlania

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Obiekty były rysowane w kolejności numerów, czyli powstania, a kreskowania zawsze
pod resztą. Nie dało się przesunąć obiektu na wierzch ani zasłonić nim innych.
ADR 0002 zapowiadał, że polecenie PORZĄDEKRYS zerwie związek „kolejność = ID”.

## Decyzja

1. **Klucz w obiekcie.** `Entity::drawKey` mówi, na którym miejscu obiekt jest
   rysowany; 0 to jego własny numer. Przesuwane obiekty wymieniają się kluczami
   z tymi, które mijają, tak jak w tabeli SORTENTSTABLE AutoCAD-a. Dzięki temu
   nowy obiekt zawsze trafia na wierzch. Dokument nadal trzyma obiekty według
   numerów, a kolejność rysowania daje `DrawOrder.hpp`.
2. **Kreskowania** i rzutnie leżą pod wszystkim, dopóki `Entity::ordered` jest
   fałszem. Pierwsza zmiana kolejności w danej przestrzeni zapisuje ich bieżące
   miejsce i od tej pory liczy się ono tak samo jak u innych obiektów.
3. **PORZĄDEKRYS** ma opcje Nad, Pod, Wierzch i Spód (Enter = Spód, jak
   w AutoCAD-zie). NAWIERZCH, NASPÓD, NADOBIEKT i PODOBIEKT to nazwy własne
   dla pozycji menu.
4. **Bloki, kopie i schowek** zachowują wzajemną kolejność obiektów.
5. **MCAD**: pola `draw_key` i `ordered`, schemat 19, tylko gdy są potrzebne.
6. **DXF**: obiekty są zapisywane w kolejności rysowania, więc AutoCAD widzi ją bez
   dodatkowej tabeli. Kreskowanie, które nie leży po prostu na spodzie, dostaje
   znacznik ORDERED w danych aplikacji. Przy odczycie obowiązuje SORTENTSTABLE.

## Konsekwencje

- Kreskowanie w pliku DXF bez SORTENTSTABLE i bez naszego znacznika nadal leży
  na spodzie, choć AutoCAD rysuje je według numeru.
- Po zapisie do DXF i odczycie obiekty mają nowe numery w kolejności rysowania.
- Miejsce rzutni na arkuszu nie jest zapisywane do DXF.
