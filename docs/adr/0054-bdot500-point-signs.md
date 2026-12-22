# ADR 0054: Paczka znaków punktowych BDOT500

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

[ADR 0052](0052-packages.md) wprowadził paczki i próbę z dziesięcioma znakami. Druga część
Marketplace to komplet znaków punktowych z załącznika nr 4 do rozporządzenia o BDOT500
i mapie zasadniczej (Dz.U. 2021 poz. 1385): osnowa, granice, ewidencja, uzbrojenie terenu
i obiekty topograficzne.

## Decyzja

1. **64 bloki w jednej paczce**, narysowane przez skrypt `docs/paczki/bdot500_punktowe.py`.
   Wymiary można porównać z rozporządzeniem, a paczkę zrobić od nowa jednym uruchomieniem.
2. **Warstwa ma nazwę kodu**, a blok kodu i opisu, na przykład „SUWH hydrant”. Znaki o kilku
   postaciach (EGPG, SUPW) mają kilka bloków na jednej warstwie.
3. **Opis zależny od obiektu jest atrybutem**: numer punktu osnowy i granicy, wysokość pikiety,
   rodzaj sieci przy włazie, opis obiektu OTWI. Stała litera sieci jest zwykłym tekstem.
4. **Czarne znaki mają warstwę białą**: na ciemnym tle są widoczne, a drukują się na czarno.
5. **Gdy tabela wymiarów nie zgadza się z rysunkiem znaku, ważniejszy jest rysunek.** Dotyczy to
   promienia łuków drzewa liściastego (OTZL, 0,7 zamiast 0,8 mm) i mniejszych łuków wieży
   telekomunikacyjnej (SUTW, 1,3 zamiast 0,8 mm). Łopata turbiny (SUEA) ma 1,8 mm wzdłuż
   przeciwprostokątnej, bo tylko wtedy cały znak ma podaną szerokość 3 mm.
6. **Kreskowanie ze skryptu trzyma się tylko podanych obiektów.** Wcześniej `add_hatch(obiekt)`
   wiązało wypełnienie także z innymi obiektami o wspólnej krawędzi, więc po usunięciu obrysu
   pomocniczego przeskakiwało na sąsiedni. Wyszło to przy rombie osnowy magnetycznej.

## Konsekwencje

- Znaki liniowe i powierzchniowe, także te same obiekty w postaci obrysu z literą, dojdą
  razem z rodzajami linii ze znakami.
- Znaki nie zasłaniają tego, co jest pod nimi, choć rozporządzenie tego wymaga
  (na przykład przy punktach granicznych).
- Komora podziemna (SUPK) i właz (SUPW) są czarne. Jeśli rodzaj sieci jest znany, kolor
  zmienia się w rysunku.
