# ADR 0043: Warstwy, których się nie drukuje

- Status: przyjęty
- Data: 2026-12-22

## Decyzja

1. `Layer::printed` mówi, czy warstwa trafia na wydruk. Na ekranie, także na arkuszu,
   widać ją zawsze; pomija ją dopiero `EntityPainter` z `DrawStyle::printing`, którego
   używają wydruk, PDF i podgląd wydruku.
2. Przełącza ją ikona drukarki w Menedżerze właściwości warstw, jak w AutoCAD-zie.
   Rozwijana lista warstw jej nie ma, bo w AutoCAD-zie też jej tam nie ma.
3. Rzutnia na niedrukowanej warstwie nadal drukuje swoją zawartość; ramek rzutni
   nie drukujemy nigdy.
4. DXF ma to w grupie 290 warstwy i w bicie 8 zapisanych stanów. Warstwa DEFPOINTS
   jest po wczytaniu z DXF zawsze niedrukowana, jak w AutoCAD-zie.
5. Format natywny ma wersję 22, używaną tylko wtedy, gdy jest taka warstwa.
