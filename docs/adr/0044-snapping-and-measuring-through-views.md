# ADR 0044: Przyciąganie i wymiarowanie przez rzutnie

- Status: przyjęty
- Data: 2026-12-22

## Decyzja

1. Na arkuszu `SnapEngine` bierze też obiekty modelu z najwyższej rzutni pod kursorem,
   przeliczone na położenie na arkuszu (`seenThroughView`). Pomija warstwy ukryte
   i zamrożone w tej rzutni oraz punkty poza jej ramką (oprócz środków okręgów).
   Przecięcia liczą się także między modelem a obiektami arkusza.
2. Wymiar ma `viewFactor`: ile jednostek modelu mieści się w jednostce arkusza. Polecenia
   ustawiają go, gdy wszystkie mierzone punkty leżą na obiektach widocznych w jednej
   rzutni. Obiekty samego arkusza mają pierwszeństwo i mierzy się je na papierze.
3. Powiązanie takiego wymiaru (`Links::through`) pamięta rzutnię i jej ostatnie położenie.
   Wymiar podąża za obiektem w modelu, a potem za rzutnią; po zmianie skali linia
   wymiarowa zostaje w tej samej odległości na papierze.
4. Po usunięciu rzutni lub obiektu wymiar zostaje, z ostatnim mnożnikiem. Można go
   poprawić we właściwościach („Mnożnik pomiaru”).
5. DXF zapisuje to jak AutoCAD: własny DIMLFAC wymiaru w danych DSTYLE, ujemny na
   arkuszu. Tak samo czytamy wymiary AutoCAD-a.
6. Format natywny ma wersję 23, używaną tylko wtedy, gdy jest taki wymiar.

## Ograniczenia

- Wymiar trzyma się jednej rzutni; punkty w dwóch różnych mierzy się na papierze.
- ODLEG i ZMIERZGEOM na arkuszu podają długości na papierze.
- Wymiary z plików AutoCAD-a mają dobrą wartość, ale nie podążają za obiektami.
