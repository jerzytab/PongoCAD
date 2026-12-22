# ADR 0031: Regiony

## Status
Przyjęta. Częściowo zmieniona przez [ADR 0032](0032-regions-in-editing-and-autocad.md).

## Kontekst
REGION, SUMA, RÓŻNICA i ILOCZYN były w menu, ale nie działały. Pole części
z otworami dało się poznać tylko przez kreskowanie.

## Decyzja
1. **`Region` to zamknięte polilinie z łukami, które się nie przecinają.** Kontur
   biegnie w jedną stronę, a otwór w drugą, więc pole i środek ciężkości wychodzą ze
   zwykłej sumy. Elipsy i splajny zastępuje łańcuch łuków, jak w kreskowaniu.
2. **Działania liczy `combined()`** na tym samym grafie co szukanie obszaru do
   kreskowania. Dla każdej ściany grafu wiadomo, w których zbiorach leży: przejście
   przez krawędź zmienia przynależność do jej zbioru. Wynik ogranicza to, po czego
   obu stronach odpowiedź jest inna. Wspólne krawędzie i styki nie wymagają wyjątków.
3. **REGION robi osobny region z każdej zamkniętej krzywej**, także leżącej w innej (jak
   AutoCAD); otwór powstaje przez RÓŻNICĘ. Otwarte krzywe łączą się w obszary, które
   zamykają. Region zastępuje obiekty, z których powstał.
4. **SUMA, RÓŻNICA i ILOCZYN przyjmują też zamknięte krzywe**, bez wcześniejszego REGION.
   Wynik wygląda jak pierwszy obiekt i przejmuje jego identyfikator, więc
   wymiary i kreskowania dalej go śledzą. Pusty wynik niczego nie zmienia.
5. **Region nie ma uchwytów wierzchołków**, tylko środek ciężkości do przesuwania.
   ROZBIJ zamienia go w zamknięte polilinie.
6. `.mcad` ma `schema_version` 16. Starsze pliki czytają się bez zmian.
7. **DXF**: AutoCAD trzyma regiony w zamkniętym formacie ACIS, więc zapisujemy zamknięte
   polilinie ze znacznikiem. MicroCAD składa z nich region z powrotem.

## Konsekwencje
- W innych programach region z naszego DXF jest zwykłymi poliliniami.
- Regionów z plików AutoCAD-a nie czytamy.
- Region nie jest krawędzią dla PRZETNIJ i WYDŁUŻ i nie działa na nim ODSUNIĘCIE.
- Panel Właściwości podaje pole, obwód i środek ciężkości, bez momentów bezwładności.
