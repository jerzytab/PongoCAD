# ADR 0025: Splajny i elipsy w poleceniach edycji

## Status
Przyjęta. Uzupełnia [ADR 0008](0008-edit-geometry.md) i [ADR 0014](0014-splines.md).

## Decyzja
1. **ODSUŃ** splajnu i elipsy daje splajn (`Spline::offset`), bo odsunięta elipsa nie jest
   elipsą. Pętle są wycinane, więc wynikiem może być kilka krzywych.
2. **PRZETNIJ i PRZERWIJ** zostawiają z elipsy łuk eliptyczny.
3. **WYDŁUŻ** prowadzi splajn dalej prosto, po stycznej. Łuk eliptyczny rośnie po elipsie.
4. **POŁĄCZ** z krzywą w łańcuchu daje jeden splajn o tym samym kształcie. Łuki jednej
   elipsy zostają łukiem eliptycznym.
5. **ZAOKRĄGL** szuka okręgu stycznego numerycznie. Zamknięte krzywe zostają całe.

## Konsekwencje
- Odsunięcie jest przybliżeniem o małym, kontrolowanym błędzie i ma więcej punktów
  sterujących niż oryginał.
- FAZUJ działa dla linii, łuków i polilinii ([ADR 0029](0029-revision-cloud-and-arc-chamfer.md)).
