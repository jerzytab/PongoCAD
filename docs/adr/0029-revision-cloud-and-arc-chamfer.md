# ADR 0029: Chmurka rewizji i fazowanie łuków

## Status
Przyjęta.

## Kontekst
CHMURKA była w menu, ale nie działała. FAZUJ przyjmował tylko linie i proste odcinki
polilinii.

## Decyzja
1. **Chmurka to zwykła polilinia z łukami** (`makeRevisionCloud()`), bez nowego rodzaju
   obiektu. Działają na niej wszystkie polecenia edycji, zapis i DXF.
2. **Łuki są równe i kończą się w narożnikach obrysu.** Skręt poniżej 20° nie jest narożnikiem,
   więc polilinia udająca krzywą nie dostaje łuku na każdym odcinku.
3. **Długość łuku 0 znaczy „dobierz”**: około 24 łuków na chmurkę, niezależnie od skali rysunku.
4. **Kształty**: prostokąt, wielokąt i obiekt. Obiekt zamienia się w chmurkę i zachowuje
   warstwę oraz identyfikator.
5. **Odległość fazy na łuku liczy się wzdłuż łuku** od narożnika. Łuk, który nie sięga
   narożnika, jest najpierw przedłużany po swoim okręgu.
6. **FAZUJ z opcją „Polilinia” ścina też narożniki przy łukach.** Gładkie przejście
   łuku w linię nie jest narożnikiem.

## Konsekwencje
- Program nie pamięta, że polilinia jest chmurką, więc długości łuku nie da się zmienić później.
- Nie ma rysowania chmurki z wolnej ręki.
- FAZUJ nie przyjmuje okręgów, elips ani splajnów. ZAOKRĄGL z opcją „Polilinia” nadal
  zmienia tylko narożniki między odcinkami prostymi.
