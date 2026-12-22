# ADR 0049: Wpisywanie długości i kąta w okienkach na rysunku

- Status: przyjęty
- Data: 2026-12-22

## Decyzja

1. Narzędzie oznacza w `ToolPreview`, które etykiety można wpisać (`PreviewField`) i od
   jakiego punktu są mierzone. Resztę robi płótno, więc narzędzia nadal dostają tylko punkt.
2. Okienka otwiera dopiero Tab; bez niego liczby idą do konsoli. Następne Taby przechodzą
   między długością a kątem. Liczba wpisana przed pierwszym Tabem staje się długością.
   Wpisana wartość trzyma, a drugą nadal ustala kursor. Enter lub kliknięcie stawia punkt
   i zamyka okienka.
3. W okienkach przecinek jest dziesiętny; współrzędne `60,20` wpisuje się w konsoli.
   Prostokąt ma szerokość i wysokość.
4. Wpisany kąt jest ważniejszy od przyciągania i śledzenia. Bez wpisanej długości punkt
   jest rzutem kursora na kierunek, zawsze po wpisanej stronie.
5. Kąt jest bezwzględny, w jednostkach i od kierunku zerowego rysunku (JEDN).

## Ograniczenia

- Uchwyty i okrąg nie mają jeszcze wpisywanych okienek; promień wpisuje się w konsoli.
