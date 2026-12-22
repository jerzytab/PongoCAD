# ADR 0058: Skarpy, wały i groble z dwóch krawędzi

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

W paczce BDOT500 ([ADR 0056](0056-marks-in-linetypes.md)) brakowało skarpy umocnionej,
skarpy nieumocnionej, wału przeciwpowodziowego i grobli. Tych znaków nie da się narysować
rodzajem linii, bo długość i rozstaw kresek zależą od dwóch krawędzi naraz.

## Decyzja

1. **Jedno narzędzie, dwa wejścia.** Polecenie `SKARPA` prosi o górną i dolną krawędź: gotowy
   obiekt albo narysowaną linię. Znak z Biblioteki działa tak samo, tylko zaczyna od rysowania
   i nadaje wygląd z paczki.
2. **Kreski według rozporządzenia.** Na przemian długa do podnóża i krótka do połowy, co pół
   średniej szerokości zbocza. Rozstaw jest lekko dopasowany, żeby na obu końcach wypadła
   długa kreska. Krawędzie mogą się stykać końcami, biec w przeciwnych kierunkach albo być
   zamknięte, jak przy kopcu.
3. **Kierunek kresek** jest prostopadły do górnej krawędzi. Na załamaniach zmienia się
   stopniowo, więc kreski rozchodzą się wachlarzem. Kreskę, która przecięłaby sąsiednią,
   pomijamy.
4. **Wał i grobla to dwa zbocza.** Po jednym zboczu narzędzie od razu prosi o następne.
5. **Kreski jednego zbocza są jednym blokiem** „Skarpa 1”, „Skarpa 2”... Zaznacza się je i usuwa
   jednym kliknięciem, a `ROZBIJ` daje zwykłe linie. DXF nie potrzebuje niczego nowego.
6. **Wskazana krawędź zostaje taka, jaka była**, bo często jest też krawędzią drogi albo działki.
   Wygląd znaku dostają tylko krawędzie narysowane w poleceniu.
7. **Nowy rodzaj znaku** `slope` w bloku: pierwsza polilinia to góra, druga podnóże, a pierwsza
   linia pokazuje kreskę. Rysunek z takim wzorem ma schemat pliku 28, inne się nie zmieniają.

## Konsekwencje

- Kreski nie idą za krawędzią po jej zmianie. Trzeba usunąć blok i użyć polecenia jeszcze raz.
- Bloki „Skarpa N” są widoczne na liście bloków.
- Jedno zbocze może mieć najwyżej 5000 kresek. Dłuższe trzeba podzielić.
- W paczce brakuje jeszcze bramy, furtki i wiaty.
