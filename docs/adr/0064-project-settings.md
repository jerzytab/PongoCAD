# ADR 0064: Właściwości projektu i kolor tła

## Status

Przyjęta.

## Kontekst

Obszar rysunku miał stały, ciemny kolor. Wiele osób woli jasne tło, a do tego różne projekty
łatwiej odróżnić, gdy wyglądają inaczej. W AutoCADzie kolor tła jest ustawieniem programu.

## Decyzja

1. **Kolory należą do rysunku** (`ProjectSettings` w `Document`) razem z nazwą projektu, autorem
   i uwagami. Zmienia je polecenie WŁAŚCIWOŚCIRYS (Plik → Właściwości projektu) jako jeden krok,
   który można cofnąć.
2. **Rysunek bez własnych kolorów** bierze domyślne z programu. Okno pozwala je zmienić, więc
   jedno tło dla wszystkich rysunków też jest możliwe.
3. **Siatka** jest dobierana do tła, chyba że ma własny kolor. Domyślny kolor siatki działa tylko
   z domyślnym tłem.
4. **Na jasnym tle** linie prawie białe są czarne, tak jak na arkuszu. Ciemne są też kursor, znak
   układu współrzędnych i napisy. Dane obiektów się nie zmieniają.
5. **Plik `.mcad`** ma schemat 32, ale tylko wtedy, gdy projekt ma jakieś właściwości.

## Konsekwencje

- Arkusze i wydruk zostają białe.
- DXF nie ma miejsca na te dane. Program mówi o tym przy zapisie.
- Czarne linie na ciemnym tle nadal są czarne, jak w AutoCADzie.
