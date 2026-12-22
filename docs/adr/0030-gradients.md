# ADR 0030: Wypełnienie gradientem

## Status
Przyjęta.

## Kontekst
GRADIENT był w menu i na pasku, ale nie działał, a gradienty z DXF stawały się
wypełnieniem jednolitym.

## Decyzja
1. **Gradient to kreskowanie z polem `Hatch::gradient`** zamiast nowego rodzaju
   obiektu. Szukanie obszaru, wyspy, zespolenie z konturem, wskazywanie i edycja
   działają bez zmian. Wzór jest wtedy jednolity, a kąt gradientu to kąt kreskowania.
2. **Pięć kształtów i dwa kolory.** Odmiany „INV” z AutoCAD-a to te same kształty
   z zamienionymi kolorami, więc nie są osobną wartością. W oknie jest do tego
   przycisk „Zamień kolory”.
3. **Układ kolorów liczy `gradientFill()`** z obrysu obszaru w układzie obróconym
   o kąt gradientu. Wynik to linia albo okręgi z listą kolorów; korzystają z niego
   ekran, wydruk i próbki w oknie.
4. **Kolory gradientu są zwykłymi kolorami RGB**, bez „JakWarstwa”. Wydruk
   monochromatyczny zamienia je na odcienie szarości.
5. **GRADIENT i KRESKOWANIE to jedno narzędzie** z osobno pamiętanym kątem.
6. `.mcad` ma `schema_version` 15. Starsze pliki czytają się bez zmian.
7. **DXF**: grupy 450–470 czytamy wprost z pliku i dopisujemy po zapisie, bo
   libdxfrw ich nie zna. Nieznana nazwa kształtu daje gradient liniowy.

## Konsekwencje
- Przesunięcie jest włączone albo wyłączone; pośrednie wartości z DXF są zaokrąglane.
- Położenie środka i układ kolorów są przybliżeniem tego, co rysuje AutoCAD.
- Gradient jednokolorowy z DXF wchodzi jako dwukolorowy.
- ROZBIJ nie rozkłada gradientu, tak jak wypełnienia jednolitego.
