# ADR 0004: Rysowanie płótna z cullingiem i cache sceny

- **Status**: Zaakceptowane
- **Data**: 2026-12-20

## Kontekst

`CanvasWidget::paintEvent` przy każdym ruchu myszy rysował od nowa tło, siatkę i wszystkie obiekty dokumentu, także te poza ekranem. Do tego:
- zaznaczenie było wektorem przeszukiwanym liniowo dla każdego rysowanego obiektu,
- pióro obiektów miało 1,35 px, co w Qt oznacza wolną ścieżkę pełnego strokera,
- łuki dzielono na 16–144 odcinki niezależnie od ich rozmiaru na ekranie.

Przy 50 tys. obiektów (Release, 1600×900, `opencad2d_ui_benchmarks`) jedna klatka trwała 374 ms. Przy zaznaczeniu wszystkiego trwała 1,6 s.

## Decyzja

1. **Culling**: obiekty pobieramy przez `Document::queryEntities(Viewport::visibleWorldBounds())`, a uchwyty rysujemy tylko dla widocznych obiektów.
2. **Pióro obiektów: kosmetyczne 1 px.** Pióra zaznaczenia i podglądów zostają bez zmian.
3. **Łuki** dzielimy na tyle odcinków, żeby błąd cięciwy nie przekraczał 0,25 px przy bieżącym zoomie (od 2 do 256).
4. **`core::model::SelectionSet`**: kolejność dodania plus haszowany zbiór, czyli `contains` w O(1). Ma też rewizję.
5. **Cache sceny**: tło, siatka, obiekty i zwykłe uchwyty są w pixmapie. Kluczem są: wskaźnik dokumentu, `Document::revision()`, `SelectionSet::revision()`, `Viewport::revision()`, rozmiar, DPR, widoczność siatki i widoczność uchwytów. W każdej klatce rysujemy tylko nakładki: obiekt pod kursorem, uchwyt najechany lub aktywny, podglądy narzędzi, OSNAP, ViewCube, krzyż kursora i dynamiczne wprowadzanie.

Rewizje to liczniki zwiększane przy każdej zmianie. Nie trzeba więc ręcznie unieważniać cache ani porównywać liczb `double`.

## Konsekwencje

Wyniki w Release, 50 tys. obiektów, 1600×900:

| Klatka | Przed | Po |
|---|---|---|
| Ruch myszy, cały rysunek | 374 ms | 1,0 ms |
| Ruch myszy, wszystko zaznaczone | 1,58 s | 1,0 ms |
| Ruch myszy, przybliżenie (~6% rysunku) | 282 ms | 1,6 ms |
| Przesuwanie widoku, cały rysunek | 368 ms | 56 ms |
| Przesuwanie widoku, przybliżenie | 280 ms | 15 ms |

- **Zmiana wyglądu**: linie obiektów mają 1 px zamiast 1,35 px. Podświetlenie obiektu pod kursorem jest rysowane nad obiektem, a nie pod nim.
- **Obowiązek**: wszystko, co zmienia wygląd sceny, musi zmienić jeden ze składników klucza. Zmiany dokumentu przechodzą przez metody `Document`, które zwiększają rewizję. Nowy stan płótna, który wpływa na scenę, trzeba dopisać do `SceneCacheKey`. Testy w `tests/ui/test_canvas_render.cpp` porównują obraz z cache z obrazem z nowego płótna.
- **Dalej**: przy przesuwaniu widoku całego rysunku scena nadal jest rysowana od nowa (56 ms). Kolejnym krokiem może być przesuwanie gotowej pixmapy i dorysowywanie tylko odsłoniętych pasów. Przy 50 tys. zaznaczonych przesuwanie jest drogie przez grube pióra zaznaczenia. AutoCAD w takiej sytuacji ogranicza liczbę obiektów z uchwytami (GRIPOBJLIMIT).
