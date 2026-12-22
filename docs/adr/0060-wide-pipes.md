# ADR 0060: Szerokie przewody

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Rozporządzenie o BDOT500 każe rysować oś przewodu, gdy jego średnica na mapie jest mniejsza niż
1,5 mm. Szerszy przewód rysuje się obiema krawędziami, z opisem między nimi. W skali 1:500 to
75 cm w terenie.

## Decyzja

1. **Opcja `Średnica (S)`** przy rysowaniu przewodu z Biblioteki. Podaje się milimetry, na
   przykład `1000`, a dla kanału wysokość i szerokość: `800/1200`. Zero usuwa średnicę.
2. **Średnica trafia do opisu** po jego pierwszym słowie: `w` daje `w1000`, a `w proj.` daje
   `w1000 proj.`
3. **Program sam wybiera oś albo krawędzie.** Granicą jest wysokość opisu w znaku, czyli 1,5 mm.
4. **Krawędzie są zwykłymi poliliniami, a opisy zwykłymi tekstami.** Dzięki temu działają na nich
   wszystkie polecenia i otwiera je każdy program CAD. Plik nie potrzebuje nowego schematu.
5. **Opis stoi na środku prostego odcinka**, mniej więcej co 50 mm mapy, żeby nie wchodził na
   krawędź w załamaniu.
6. Krawędzie przewodu projektowanego są kreskowane tak jak jego oś.

## Konsekwencje

- Oś szerokiego przewodu nie zostaje w rysunku. Zmiana średnicy wymaga narysowania go od nowa.
- Opcja jest przy każdym znaku liniowym z opisem w linii, także przy kablach, dla których
  rozporządzenie nie przewiduje krawędzi.
- W paczce, która w innych skalach pomniejsza znaki, granica maleje razem z opisem.
- Końce przewodu są otwarte, jak na wzorze.
