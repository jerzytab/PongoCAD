# ADR 0011: Rodzaje i szerokości linii

## Status
Przyjęta — etap 7, część druga (7b).

## Kontekst
Osie, krawędzie ukryte i kontury różnią się na rysunku technicznym rodzajem
i szerokością linii. Pliki z AutoCAD-a mają też własne rodzaje linii, których
nie wolno zgubić przy zapisie.

## Decyzja
1. **Rodzaje linii są tabelą w `Document`** (nazwa, opis, wzór jak w DXF:
   kreska > 0, przerwa < 0, kropka 0). Nowy rysunek ma wzory metryczne
   z `acadiso.lin`. Import dodaje swoje, a przy tej samej nazwie wzór z pliku
   zastępuje nasz. Tabela tylko rośnie, więc nie wymaga cofania.
2. **Obiekt i warstwa** mają rodzaj i szerokość linii; obiekt także własną
   skalę wzoru. Szerokości to setne części milimetra, tylko wartości z DXF.
   Ustawienia bieżące i skala globalna to `LineSettings`, zmieniane jednym
   poleceniem `SetLineSettingsCommand`.
3. Kopie, odsunięcia, części po rozbiciu itd. dostają wygląd oryginału przez
   `NewEntitySpec::like()`, żeby nowa cecha nie wymagała zmian w narzędziach.
4. **Podział na kreski** liczy `dashSpans()` w `core` (przyda się do wydruku).
   Jak w AutoCAD-zie linia zaczyna się i kończy kreską, za krótka jest ciągła,
   a wzór polilinii zaczyna się od nowa w każdym wierzchołku. Liczone są tylko
   kreski widoczne na ekranie. Wzór krótszy niż 4 piksele rysujemy ciągle.
5. **Szerokość na ekranie** nie zależy od powiększenia: do 0,25 mm jeden
   piksel, dalej 4 piksele na milimetr. Widoczność przełącza SZERLINII; domyślnie
   jest włączona (inaczej niż w AutoCAD-zie), żeby wybór od razu było widać.
6. `.mcad` ma `schema_version` 3. Starsze pliki czytamy z liniami ciągłymi.
7. libdxfrw nie zapisuje skali wzoru obiektu (grupa 48), więc adapter dopisuje
   ją do gotowego pliku.

## Konsekwencje
- Z rodzajów linii z literami i symbolami (np. `—GAZ—`) zostają same kreski.
- Nie ma wczytywania plików `.lin` ani usuwania nieużywanych rodzajów.
- „JakBlok” w DXF jest czytany jak linia ciągła o domyślnej szerokości do czasu
  bloków (etap 8).
- Warstwy „Osie” i „Ukryte” w nowym rysunku mają od razu CENTER i HIDDEN.
