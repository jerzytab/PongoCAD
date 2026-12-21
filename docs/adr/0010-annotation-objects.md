# ADR 0010: Punkt, elipsa i tekst

## Status
Przyjęta — etap 7, część pierwsza (7a).

## Kontekst
Rysunek techniczny wymaga opisów, a `core` nie zna Qt, więc nie może zapytać
o czcionki. Bez szerokości tekstu nie działa jednak wybór, zoom ani wyrównanie.

## Decyzja
1. Nowe typy w `EntityGeometry` (na końcu wariantu): `Point`, `Ellipse`, `Text`.
2. **Elipsa** jak w DXF: środek, wektor osi wielkiej, stosunek osi (0, 1],
   parametry początku i końca; równe parametry = cała elipsa. Gdy druga oś jest
   dłuższa, `normalized()` zamienia osie.
3. **Tekst**: jeden typ dla TEKST i WTEKST, wiersze rozdziela `\n`. Wysokość to
   wysokość wielkiej litery. Szerokości znaków Arial są tabelą w `core`; kanwa
   dopasowuje do nich kontur czcionki, więc brak Arial nie zmienia rysunku.
   Tekst wybiera się w całej jego ramce. LUSTRO zostawia go czytelnym
   (jak MIRRTEXT = 0).
4. **Wpisywanie**: narzędzie zgłasza `wantsText()`, a kanwa oddaje mu wszystkie
   drukowalne klawisze (także AltGr). Linia poleceń przekazuje współrzędne,
   opcje i tekst do trwającego polecenia, zanim uzna je za nazwę polecenia.
5. **DXF**: jeden wiersz → TEXT, wiele → MTEXT. Przy imporcie formatowanie
   MTEXT jest usuwane, a tekst łamany do szerokości kolumny. „Embedded Object”
   z AutoCAD 2018+ jest wycinany, bo libdxfrw nadpisałby nim położenie.
6. Format `.mcad` ma `schema_version` 2. Wersja 1 nadal się otwiera.
7. OSNAP: „Punkt” i „Punkt wstawienia”. Środek łapany przez obwód ustępuje
   teraz kwadrantom, przecięciom i końcom na tym obwodzie.

## Konsekwencje
- Elipsa może być krawędzią dla PRZETNIJ/WYDŁUŻ, ale sama nie jest cięta.
  ODSUNIĘCIE jej nie obsługuje: krzywa równoległa do elipsy nie jest elipsą.
- Przecięć elipsy z łukami szuka się numerycznie; sama styczność nie jest
  zgłaszana.
- Dalej w etapie 7: style tekstu, rodzaje i grubości linii, splajn, wymiary,
  kreskowanie.
