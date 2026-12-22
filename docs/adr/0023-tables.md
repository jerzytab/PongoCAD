# ADR 0023: Tabele

## Status
Przyjęta.

## Kontekst
Wykaz części i tabliczka z danymi to wiersze i kolumny tekstów. W AutoCAD-zie służy do
tego ACAD_TABLE: bardzo rozbudowany obiekt, którego libdxfrw nie zna. Bez AutoCAD-a
nie da się sprawdzić, czy przyjmie on ACAD_TABLE zapisany przez nas, a plik z błędnym
obiektem mógłby się w ogóle nie otworzyć.

## Decyzja
1. **Osobny typ `geo::Table`**: lewy górny narożnik, szerokości kolumn, wysokości
   wierszy i teksty komórek. Tekst łamie się do szerokości kolumny, a wiersz rośnie
   razem z nim. Pierwszy wiersz może być tytułem na całą szerokość.
2. **Edycja w oknie z siatką** (`TableDialog`). TABELA otwiera je przed wskazaniem miejsca,
   TABEDYCJA i dwuklik otwierają je dla istniejącej tabeli. `\P` zaczyna nową linię.
3. **Do DXF tabela trafia jako INSERT bloku `*T…` z jej rysunkiem**, który pokaże każdy
   program. Komórki idą w danych rozszerzonych aplikacji MICROCAD.
4. **Przy odczycie** ACAD_TABLE i nasz INSERT stają się tabelą, jeśli teksty i ramka
   zgadzają się z blokiem. W przeciwnym razie zostaje blok z rysunkiem.
   `DxfTables` przerabia plik przed odczytem i po zapisie, jak `DxfAttributes`.
5. **Format `.mcad` ma wersję 12.** Starsze pliki nie mają tabel.

## Konsekwencje
- W AutoCAD-zie nasza tabela jest blokiem: widać ją, ale komórek nie edytuje się jak
  w tabeli.
- Dane tabeli większe niż 16 kB nie mieszczą się w obiekcie DXF. Taka tabela wraca
  jako blok.
- Scalone komórki (poza tytułem) i bloki w komórkach zostają blokiem. Kolory, grubości
  linii i osobne wysokości tekstu komórek z AutoCAD-a przepadają przy zamianie na tabelę.
- Nie ma formuł ani stylów tabel.
