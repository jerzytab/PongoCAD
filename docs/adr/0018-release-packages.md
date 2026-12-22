# ADR 0018: Paczki programu

## Status
Przyjęta. Wersja 0.1.0; instalator i wydanie 1.0 odłożone do czasu uzupełnienia funkcji.

## Kontekst
Program ma działać na komputerze bez Qt i kompilatora. libdxfrw (GPL) i Qt (LGPL)
wymagają dołączenia tekstów licencji i udostępnienia kodu źródłowego.

## Decyzja
1. **CPack** z presetu `package` (Release, bez testów) tworzy archiwum ZIP.
2. **Wszystko leży obok `MicroCAD.exe`**, więc jest jeden oczywisty plik do uruchomienia,
   a wtyczki Qt znajdują się bez `qt.conf`. Biblioteki GCC bierzemy z kompilatora,
   którym budujemy, a nie z Qt, zbudowanego starszą wersją.
3. **Osobna paczka źródłowa** zawiera też libdxfrw w `third_party/`, z którego CMake
   korzysta, gdy folder istnieje. Buduje się więc bez pobierania (testy pobierają Catch2).
4. **Teksty licencji** są w `LICENSE` i `licenses/`, a okno „Informacje” (`O_PROGRAMIE`)
   podaje wersję, licencję i brak gwarancji.
5. Numer wersji ma jedno źródło: `project(VERSION)` w głównym `CMakeLists.txt`.

## Konsekwencje
- Pliki nie są podpisane cyfrowo, więc Windows SmartScreen może ostrzegać przy
  pierwszym uruchomieniu.
- Paczki powstają tylko dla Windows (64 bity). Linux i macOS nie są przygotowane.
- Wydając paczkę, trzeba udostępnić obok niej paczkę źródłową tej samej wersji.
