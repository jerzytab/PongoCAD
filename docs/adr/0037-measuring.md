# ADR 0037: Pomiary, LISTA, PODZIEL i ZMIERZ

- Status: przyjęte
- Data: 2026-12-22

## Decyzja

1. ODLEG, POLE, ZMIERZPROMIEŃ, ZMIERZKĄT, ID i LISTA niczego nie zmieniają
   w rysunku. Wynik trafia do okna poleceń, w jednostkach z JEDN.
   LISTA pokazuje go też w osobnym oknie, bo w oknie poleceń się nie mieści.
2. Długości i pola liczy `core/model/Measure`. Krzywa jest zamieniana na łańcuch
   odcinków i łuków z dokładnością `Fine` (elipsa i splajn różnią się od niego
   o mniej niż 1e-7 ich rozmiaru), a punkty podziału trafiają z powrotem na krzywą.
3. Zasady podziału są takie jak w AutoCAD-zie 2027 i sprawdzone z nim na liczbach:
   krzywa zamknięta dostaje też punkt w miejscu, gdzie się zaczyna; ZMIERZ liczy
   od końca bliższego kliknięciu i stawia punkt na drugim końcu, gdy wypada równo;
   okrąg i elipsa zawsze liczą się od początku; blok obraca się zgodnie z biegiem
   krzywej.
4. POLE bierze narożniki, obiekt albo punkt wewnątrz obszaru (tak jak OBWIEDNIA)
   i umie dodawać i odejmować. Otwarta krzywa jest domykana odcinkiem, którego
   nie wlicza się do długości. W odróżnieniu od AutoCAD-a działa też na łuku.

## Konsekwencje

- Pozycja menu Wstaw → Pole (pole tekstowe) nazywa się teraz WSTAWPOLE i nadal
  nie działa, bo POLE to w polskim AutoCAD-zie pomiar powierzchni.
- Nie ma ZMIERZGEOM: jego opcje są osobnymi poleceniami.
- Punkty z podziału nie podążają za obiektem, tak jak w AutoCAD-zie.
