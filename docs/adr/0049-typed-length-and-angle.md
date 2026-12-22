# ADR 0049: Wpisywanie długości i kąta w okienkach na rysunku

- Status: przyjęty
- Data: 2026-12-22

## Decyzja

1. Narzędzie oznacza w `ToolPreview`, które etykiety można wpisać (`PreviewField`) i od
   jakiego punktu są mierzone. Resztę robi płótno, więc narzędzia nadal dostają tylko punkt.
2. Pierwsza cyfra trafia do długości, Tab przechodzi do kąta i z powrotem. Wpisana
   wartość trzyma, a drugą nadal ustala kursor. Enter lub kliknięcie stawia punkt.
3. Przecinek po liczbie oznacza współrzędne, więc `60,20` wpisuje się dalej w polu przy
   kursorze. W kącie przecinek jest dziesiętny. Prostokąt ma szerokość i wysokość; tam
   przecinek przechodzi do drugiego okienka.
4. Wpisany kąt jest ważniejszy od przyciągania i śledzenia. Bez wpisanej długości punkt
   jest rzutem kursora na kierunek, zawsze po wpisanej stronie.
5. Kąt jest bezwzględny, w jednostkach i od kierunku zerowego rysunku (JEDN).

## Ograniczenia

- Uchwyty i okrąg nie mają jeszcze wpisywanych okienek; promień wpisuje się przy kursorze.
