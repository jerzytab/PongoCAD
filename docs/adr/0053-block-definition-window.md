# ADR 0053: Okno „Definicja bloku”

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

BLOK pytał w wierszu poleceń kolejno o nazwę i punkt bazowy. W AutoCAD wszystkie ustawienia
bloku są w jednym oknie i widać je przed zatwierdzeniem.

## Decyzja

1. **BLOK otwiera okno** z podziałem jak w AutoCAD: nazwa z podglądem, punkt bazowy, obiekty,
   zachowanie, jednostki, opis. Pytań w wierszu poleceń już nie ma.
2. **Blok ma cechy** (`BlockTraits`): opis, jednostkę, skalowanie proporcjonalne i zgodę na
   rozbicie. Przechodzą przez zmianę nazwy, edytor bloku i wklejanie.
   - Skalowanie proporcjonalne pilnuje skali w WSTAW i w panelu Właściwości.
   - ROZBIJ zostawia w całości blok, który na to nie pozwala, i mówi o tym.
   - WSTAW przelicza rozmiar z jednostki bloku na jednostkę z JEDN. Bloki bez jednostki, w tym
     wszystkie z dawnych rysunków, wstawiają się bez przeliczania.
3. **Wskazywanie na rysunku** działa jak w JEDN: okno się zamyka, narzędzie `PickPoint` albo
   `PickObjects` pyta, a okno wraca z tym, co było wpisane. „Określ na ekranie” pyta dopiero po OK.
4. **Tworzenie bloku jest w `core`** (`makeBlockCommand`), a okno tylko zbiera dane. Całość to
   jedno COFNIJ. Rzutnie nie wchodzą do bloku.
5. **Zapis.** Cechy trafiają do `.mcad` w wersji 26, zapisywanej tylko wtedy, gdy jakiś blok je
   ma. W DXF są to pola rekordu bloku (70, 280, 281) i opis (4), tak jak w AutoCAD.

## Konsekwencje

- W oknie nie ma tego, czego MicroCAD nie obsługuje: „Opisowy” z orientacją do arkusza,
  „Hiperłącze…”, współrzędnej Z i przycisku „Pomoc”.
- Nowy blok ma domyślnie jednostkę rysunku, więc rysunek z takim blokiem zapisuje się w wersji 26,
  chyba że rysunek nie ma jednostki.
