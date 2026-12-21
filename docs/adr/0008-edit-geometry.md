# ADR 0008: Geometria edycji (UTNIJ, WYDŁUŻ, ZAOKRĄGL, FAZUJ, PRZERWIJ, POŁĄCZ)

## Status
Przyjęta — etap 6.

## Kontekst
Polecenia edycji muszą działać jednakowo na liniach, łukach, okręgach
i poliliniach (także z łukami w bulge). Pisanie osobnego kodu dla każdej pary
„polecenie × typ obiektu” mnożyłoby przypadki i błędy.

## Decyzja
1. Cała geometria edycji jest w `core_model` (`EditGeometry.hpp`), bez Qt,
   jako czyste funkcje zwracające `std::expected<…, EditError>`.
   Komunikat błędu jest po polsku i trafia wprost do wiersza poleceń.
2. Wewnątrz każdy obiekt zamieniany jest na **ścieżkę**: ciąg odcinków
   `{a, b, bulge}` (jak w DXF). Okrąg to zamknięta ścieżka z dwóch półokręgów
   CCW, łuk — jeden odcinek z dodatnim bulge. Położenie na ścieżce to parametr
   `s ∈ [0, n]`; na łuku ułamek mierzony kątem.
   Wycinanie, odwracanie i wydłużanie robi się raz, na ścieżce.
3. Wynik wraca do **tego samego typu**: linia → linie, łuk/okrąg → łuki,
   polilinia → polilinie (z zachowanymi bulge).
4. UTNIJ i WYDŁUŻ działają w trybie szybkim: krawędziami są wszystkie obiekty
   na widocznych, niezamrożonych warstwach; każde kliknięcie edytuje kolejny
   fragment aż do Enter. UTNIJ pyta indeks przestrzenny tylko o obszar obiektu.
5. ZAOKRĄGL i FAZUJ na razie tylko dla dwóch linii; promień i odległości są
   w `ToolSettings` i obowiązują do końca sesji (jak zmienne FILLETRAD/CHAMFERA).
6. Każda edycja to jedno `ReplaceEntitiesCommand` — jeden krok cofania;
   nowe obiekty dziedziczą warstwę i kolor oryginału.
7. Tryby OSNAP bez implementacji (punkt, przedłużenie, wstawienie,
   pozorne przecięcie, równolegle) zniknęły z menu zgodnie z ADR 0007.

## Konsekwencje
- Nowy typ obiektu (np. elipsa w etapie 7) potrzebuje albo zamiany na
  ścieżkę, albo jawnego błędu „nie można uciąć”.
- ZAOKRĄGL łuku z linią i polilinii (opcja „Polilinia”) to dalsza praca.
- Testy: `tests/core/model/test_edit_geometry.cpp` (geometria),
  `tests/tools/test_tools.cpp` (narzędzia z `FakeHost`).
