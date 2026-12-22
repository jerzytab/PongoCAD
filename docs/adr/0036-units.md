# ADR 0036: Jednostki rysunku (JEDN)

- Status: przyjęte
- Data: 2026-12-22

## Kontekst

Program pokazywał i czytał liczby tylko dziesiętnie, a kąty w stopniach od osi X,
przeciwnie do ruchu wskazówek zegara. Geodeci pracują w gradach, zgodnie
z ruchem wskazówek i od północy, a część rysunków jest w metrach lub calach.

## Decyzja

1. `DrawingUnits` należy do dokumentu i zmienia się poleceniem, więc działa
   Cofnij. Geometria się nie zmienia: jednostki decydują tylko o tym, jak liczby
   są pokazywane i czytane. Domyślnie wszystko wygląda jak dotąd.
2. Są trzy rodzaje kątów, tak jak w AutoCAD-zie:
   - kierunek (linia, tekst, kreskowanie, `10<50`) liczy się od zwrotu kąta 0
     i w wybraną stronę,
   - obrót (OBRÓĆ, wstawienie bloku, kąt szyku, łuk eliptyczny) zależy tylko od
     strony,
   - zwykły kąt (rozwartość łuku, pochylenie) nie zależy od żadnego z nich.
   Narzędzie mówi przez `numberKind()`, czego oczekuje, a dostaje zawsze stopnie
   liczone przeciwnie do ruchu wskazówek zegara.
3. Zapis liczb sprawdzono z AutoCAD-em 2027 (RTOS, ANGTOS). Stopnie mają u nas
   znak `°` zamiast `d`; przy wpisywaniu działają oba.
4. `50g`, `45d30'`, `1r` i `N45dE` działają przy każdym ustawieniu. `<<45` to
   stopnie od osi X niezależnie od ustawień.
5. Obiekty wklejane z rysunku w innych jednostkach są skalowane. Bez jednostek
   po którejś stronie skala wynosi 1.
6. DXF zapisuje `$LUNITS`, `$LUPREC`, `$AUNITS`, `$AUPREC`, `$ANGBASE`, `$ANGDIR`
   i `$INSUNITS`. Plik bez `$INSUNITS` jest bez jednostek. W `.mcad` jednostki
   inne niż domyślne wymagają schematu 18.

## Konsekwencje

- Zmiana jednostki wstawiania nie przelicza tego, co już jest w rysunku.
- Wymiary mają własną dokładność w stylu wymiarowania i nie zależą od JEDN,
  tak jak dotąd.
- Grupy „Oświetlenie” nie ma, bo program rysuje w 2D.
- Pola skali, wysokości i pochylenia w oknach stylów pozostają dziesiętne.
