# ADR 0066: Zakładka z ustawieniami

## Status

Przyjęta.

## Kontekst

Polecenie OPCJE było w menu, ale nic nie robiło. Siatka, orto, śledzenie i rodzaje lokalizacji
wracały do wartości domyślnych po każdym uruchomieniu, a wielkości kursora, uchwytów i zasięgi
były stałymi w kodzie. Klawisze F3 i F7–F11 widniały w podpowiedziach, lecz nie działały.

## Decyzja

1. **OPCJE otwiera zakładkę „Ustawienia”**, a nie okno. Jest zawsze ostatnia, za rysunkami, więc
   numery kart rysunków się nie przesuwają. Działa też bez otwartego rysunku.
2. **Zmiana działa od razu** i od razu jest zapisywana. Nie ma przycisku „Zastosuj”, jest
   „Przywróć domyślne”.
3. **Jedna kopia stanu**: `CanvasPreferences` w obszarze rysowania. Dolny pasek, klawisze,
   polecenia i zakładka zmieniają ją, a sygnał `preferencesChanged()` odświeża pozostałe
   i zapisuje tylko to, co się zmieniło.
4. **`ProgramSettings`** trzyma resztę: odstęp automatycznych kopii, proponowany format zapisu
   i program Pythona.
5. **Wczytane wielkości są sprowadzane do zakresu suwaków**, więc zły wpis nie zepsuje programu.
6. **Ustawienia programu nie trafiają do rysunku.** Kolory konkretnego rysunku są nadal we
   właściwościach projektu ([ADR 0064](0064-project-settings.md)) i mają pierwszeństwo.

## Konsekwencje

- Testy okien mają własny, pusty zestaw ustawień dla każdego przypadku, bo inaczej jeden test
  zmieniałby drugi.
- Skala mapy i jednostka znaków zostają w panelu biblioteki, przy znakach, których dotyczą.
