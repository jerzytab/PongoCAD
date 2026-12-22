# ADR 0052: Paczki symboli i skryptów, panel Biblioteka

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Gotowych symboli, na przykład ponad stu znaków mapy zasadniczej, nie powinno się rysować
w każdym rysunku od nowa. Docelowo ma powstać Marketplace, czyli wspólne miejsce z paczkami.
Najpierw potrzebne są same paczki: plik, który można dodać z dysku, i miejsce, z którego
wstawia się symbole.

## Decyzja

1. **Paczka to jeden plik `.mcpack`**: tekst JSON z opisem (nazwa, wersja, autor, licencja),
   zwykłym rysunkiem MicroCAD-a i ewentualnie skryptami. Nie jest to ZIP: jeden plik tekstowy
   łatwo sprawdzić i porównać w Git, a przy rozpakowywaniu nie da się wyjść poza folder.
2. **Symbolem jest każde wstawienie bloku w tym rysunku**, a jego warstwa jest warstwą symbolu.
   Warstwa „0” oznacza warstwę bieżącą. Nie ma więc osobnej listy symboli, która mogłaby się
   nie zgadzać z rysunkiem.
3. **Do rysunku trafia tylko użyty blok** z warstwą i rodzajami linii, których potrzebuje.
   Rysunek otwiera się poprawnie u kogoś, kto paczki nie ma. Jedno wstawienie to jedno COFNIJ.
   Tabele dopasowujemy po nazwach, tak jak przy wklejaniu: blok i warstwa, które już są
   w rysunku, zostają bez zmian.
4. **Znaki mapy** rysuje się w milimetrach na mapie 1:500. Panel pyta o skalę mapy i o to, czym
   jest jednostka rysunku. W innych skalach znak ma 75% wielkości, jak każe rozporządzenie.
   O jednostkę pytamy osobno, bo nowy rysunek ma w JEDN milimetry, a mapy rysuje się w metrach.
   Na arkuszu znak ma od razu wielkość w milimetrach, co przydaje się w legendzie.
   Zwykłe bloki przeliczamy tylko według JEDN.
5. **Biblioteka** to folder `packages` w danych programu. Identyfikator paczki powstaje z nazwy
   i jest nazwą pliku; ta sama nazwa zastępuje poprzednią wersję.
6. **Bezpieczeństwo.** Plik może pochodzić od obcej osoby, więc odczyt odrzuca złe
   identyfikatory, nazwy skryptów ze ścieżką, za duże pliki i nowsze wersje formatu. Bloki to
   same dane. Skrypt z paczki wymaga takiej samej zgody jak każdy inny
   ([ADR 0051](0051-python-automation.md)), także po dodaniu nowej wersji paczki.
7. **Paczkę robi polecenie PACZKA** z bloków otwartego rysunku. Paczka
   `docs/paczki/bdot500-znaki-punktowe.mcpack` powstała tą drogą, a rysuje ją skrypt obok niej.
   Zastąpiła próbną paczkę z dziesięcioma znakami ([ADR 0054](0054-bdot500-point-signs.md)).

## Konsekwencje

- Nowy moduł `io/package` nad `core` i `io/native`. Panel nie zmienia rysunku sam:
  uruchamia narzędzie WSTAW z blokiem spoza rysunku.
- Nowa wersja paczki nie zmienia znaków już wstawionych do rysunków.
- Dwie paczki różnych autorów o tej samej nazwie zastąpią się nawzajem. Rozwiąże to dopiero
  Marketplace, w którym nazwy będą sprawdzane przy dodawaniu.
- Dla skal innych niż 1:500 rozporządzenie zmniejsza też linie 0,5 mm i 0,35 mm. Znaki punktowe
  mają tylko 0,18 mm i 0,25 mm, więc na razie tego nie robimy.
- Znak OTZL ma w tabeli rozporządzenia promień łuku 0,8 mm, co nie zgadza się z promieniem
  całego znaku 1,5 mm ani z rysunkiem. Przyjęliśmy 0,7 mm.
