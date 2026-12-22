# ADR 0034: Linie konstrukcyjne (PROSTA i PÓŁPROSTA)

- Status: przyjęte
- Data: 2026-12-22

## Kontekst

PROSTA i PÓŁPROSTA były w menu bez działania, a z plików DXF znikały.
Takie linie nie mają końca, a reszta programu zakłada, że każdy obiekt
mieści się w skończonym prostokącie: szukanie obiektów, przyciąganie,
„Pokaż wszystko”, wydruk, kreskowanie i rysowanie na ekranie.

## Decyzja

1. Jeden typ `geometry::ConstructionLine`: punkt bazowy, kierunek o długości 1
   i znacznik półprostej. Kierunek zerowy nie powstaje (`through` go odrzuca,
   czytniki plików też).
2. Dwa osobne prostokąty. `boundingBox()` jest pusty, więc linie nie wpływają
   na „Pokaż wszystko” ani na zakres wydruku, tak jak w AutoCAD-zie.
   `searchBounds()` jest nieskończony i służy do wyszukiwania. Blok z taką linią
   ma znacznik `endless` i też jest wyszukiwany wszędzie.
3. Do przecięć linia jest skracana do odcinka w pobliżu drugiego obiektu
   (`near`), więc wynik nie zależy od tego, jak daleko leży punkt bazowy.
   Do rysowania jest skracana do widoku (`within`), a wzór linii przerywanej
   liczy się od punktu bazowego i nie pływa przy przesuwaniu widoku.
4. PRZETNIJ i PRZERWIJ zostawiają półproste lub odcinki. WYDŁUŻ przedłuża
   półprostą do tyłu, dla prostej podaje powód odmowy. ZAOKRĄGL i FAZUJ
   liczą narożnik na odpowiednio długim odcinku i oddają półprostą.
5. Kreskowanie przyjmuje linie konstrukcyjne jako granicę. REGION je pomija,
   bo same nie tworzą zamkniętego obrysu.
6. `.mcad`: typy `xline` i `ray`, schemat 17 zapisywany tylko wtedy, gdy
   rysunek je zawiera. DXF: prawdziwe `XLINE` i `RAY`.
7. Polecenie nazywa się PÓŁPROSTA jak w polskim AutoCAD-zie. PROMIEŃ zostaje
   jako alias.

## Konsekwencje

- Rysunku z linią konstrukcyjną nie otworzy starsza wersja MicroCAD-a.
- Linia widziana w DXF wzdłuż osi Z nie ma kierunku na płaszczyźnie; jest
  pomijana i wymieniona w raporcie importu.
- Okno zaznaczenia nigdy nie obejmuje linii w całości; zaznacza ją okno
  przecinające albo kliknięcie.
