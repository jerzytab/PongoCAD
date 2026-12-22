# ADR 0024: Formuły, style i scalone komórki tabel

## Status
Przyjęta. Uzupełnia [ADR 0023](0023-tables.md).

## Kontekst
Pierwsze tabele miały tylko teksty i jedną wysokość liter. Dane większe niż 16 kB nie
mieściły się w obiekcie DXF, więc duża tabela wracała z pliku jako blok.

## Decyzja
1. **Formuła to tekst zaczynający się od `=`**, jak w arkuszu: działania, nawiasy, komórki
   (`B2`), zakresy (`B2:B9`) i funkcje SUMA, ŚREDNIA, LICZBA, MIN, MAX (też po angielsku).
   Model trzyma formułę, a wynik liczy się przy rysowaniu. Błąd pokazuje `#BŁĄD!`.
   Wstawienie i usunięcie wiersza lub kolumny przesuwa adresy w formułach.
2. **Styl tabeli** (`geo::TableStyle`, polecenie STYLTABELI) jest kopiowany do tabeli tak
   jak styl wymiarowy do wymiaru. Dokument pilnuje, żeby kopie zgadzały się ze spisem.
   Tabela ma własną skalę i może mieć własne wyrównanie.
3. **Scalone komórki** to prostokąty `CellBlock`. Tekst należy do lewej górnej komórki.
4. **Dane w DXF są dzielone na części po 16 000 bajtów**: pierwsza na INSERT, kolejne na
   liniach i tekstach bloku `*T…`. Gdy którejś brakuje, zostaje blok z rysunkiem.
5. **Format `.mcad` ma wersję 13.** Tabele ze starszych plików dostają styl
   „Tabela <styl tekstu>”.

## Konsekwencje
- Nieużywane style tabel i wybór bieżącego stylu nie przechodzą przez DXF.
- Pliki DXF z pierwszą, niewydaną wersją danych tabeli wczytują się z tabelą jako blokiem.
- Kolory i grubości linii poszczególnych komórek nadal nie są obsługiwane.
