# ADR 0059: Brama, furtka i wiata

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

To ostatnie znaki, których brakowało w paczce liniowej i powierzchniowej BDOT500
([ADR 0056](0056-marks-in-linetypes.md)). Brama i furtka mają szerokość rzeczywistą, ale łuki
zawsze 3 mm na mapie, a ogrodzenie jest między słupkami przerwane. Wiata ma w każdym narożniku
kwadrat o boku 1 mm.

## Decyzja

1. **Brama i furtka:** wskazuje się na ogrodzeniu dwa słupki i stronę otwierania. Zamiast
   drugiego słupka można wpisać szerokość. Łuk furtki jest przy pierwszym słupku.
2. **Ogrodzenie przerywa się samo**, gdy oba słupki stoją na tej samej linii. W zamkniętym
   ogrodzeniu znika krótsza część. Cofnięcie przywraca całość jednym krokiem.
3. **Brama jest jednym blokiem** „OTOB brama 1”, „OTOB brama 2”... Blok nie skaluje się przez
   wstawienie, bo wtedy rozciągnęłyby się też łuki.
4. **Dwa nowe rodzaje znaków** w bloku. `opening`: pierwsza polilinia rozciąga się między
   słupkami, a reszta zachowuje wielkość przy najbliższym słupku albo na środku.
   `area_corners`: to, co stoi w pierwszym narożniku obrysu, trafia do każdego.
5. **Kwadrat wiaty leży wzdłuż obu boków narożnika**, więc przy kącie innym niż prosty jest
   równoległobokiem. Punkt na prostym boku nie dostaje kwadratu.
6. Rysunek z takim wzorem ma schemat pliku 29. Inne się nie zmieniają.

## Konsekwencje

- Przerywana jest jedna wskazana linia. W ekranie akustycznym, który ma dwie równoległe
  krawędzie, drugą trzeba przerwać poleceniem `PRZERWIJ`.
- Usunięcie bramy nie zamyka przerwy w ogrodzeniu.
