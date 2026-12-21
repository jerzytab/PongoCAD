# ADR 0017: Układy wydruku

## Status
Przyjęta — etap 8, część druga (8b).

## Kontekst
Rysunek w modelu ma wymiary rzeczywiste. Do druku potrzebny jest arkusz, na którym
widać fragmenty modelu w wybranej skali razem z ramką i opisami. Dotychczasowe
zakładki „Układ1” i „Układ2” były atrapą.

## Decyzja
1. **Przestrzeń jest cechą obiektu.** `Entity::space` mówi, czy obiekt leży w modelu,
   czy na arkuszu układu. `Document` pamięta bieżącą przestrzeń; `queryEntities()`
   i `computeExtents()` widzą tylko ją, a `addEntity()` w niej umieszcza obiekty.
   Narzędzia, OSNAP, uchwyty i cofanie działają więc na arkuszu bez osobnego kodu.
   Zmiana zakładki nie jest zmianą rysunku.
2. **Jednostką arkusza jest milimetr papieru**, początek leży w jego lewym dolnym rogu.
   Skala 1:50 oznacza 1 mm papieru na 50 jednostek modelu.
3. **Rzutnia (`SheetView`) to kolejny rodzaj `EntityGeometry`**: ramka na arkuszu, środek
   widoku i skala. Wybiera się ją za ramkę. Zmiana rozmiaru ramki nie przesuwa modelu.
   Rzutnia nie może leżeć w modelu ani w bloku.
4. **Widok w rzutni** zmienia się po dwukrotnym kliknięciu kółkiem i środkowym
   przyciskiem. Do rysunku trafia dopiero wynik, jako jeden krok cofania.
5. **`EntityPainter`** rysuje obiekty na ekranie, w podglądzie, w rzutniach i na wydruku.
   Na papierze szerokości linii są rzeczywiste, a biel staje się czernią.
   Ramek rzutni nie drukujemy.
6. **Wydruk** to `paintPage()` na `QPdfWriter` albo `QPrinter`. Model drukuje się bez
   układu przez tymczasową rzutnię, dopasowaną lub w skali.
7. `.mcad` ma `schema_version` 9 (`layouts`, `space`, obiekt `sheet_view`).
8. **DXF:** pierwszy układ leży w ENTITIES, następne w blokach `*Paper_Space0…`.
   Obiekty LAYOUT i brakujące pola VIEWPORT, których libdxfrw nie zna, dopisujemy
   i odczytujemy sami, jak przy kreskowaniach (ADR 0013). Marginesy zapisujemy jako 0,
   bo AutoCAD liczy współrzędne od obszaru wydruku, a my od rogu arkusza.

## Konsekwencje
- Skale zakładają, że jednostką rysunku jest milimetr.
- Na arkuszu nie można przyciągać do obiektów widocznych w rzutni, a wymiar
  narysowany na arkuszu mierzy milimetry papieru.
- Rzutnie są prostokątne i nieobrócone; obrócone i trójwymiarowe z DXF są pomijane
  i wymieniane w raporcie. Import pomija też układy bez obiektów.
- Margines układu nie zapisuje się w DXF.
- Sterownik drukarki może obciąć to, co leży poza jego obszarem wydruku.
