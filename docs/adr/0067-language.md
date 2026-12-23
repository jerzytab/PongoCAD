# ADR 0067: Język programu i komend

## Status

Przyjęta. Etap 1 z 3: komendy i konsola.

## Kontekst

Program ma działać po polsku i po angielsku. W AutoCAD-zie język wybiera się przy instalacji,
a polska wersja przyjmuje angielskie nazwy tylko z podkreślnikiem.

## Decyzja

1. **Język to ustawienie** (Ustawienia → Język), działa od następnego uruchomienia. Oba języki
   są w programie od razu.
2. **Nazwy komend działają w obu językach zawsze**, bo żadna nie oznacza dwóch poleceń; pilnuje
   tego test. Po `_` działają tylko angielskie. Język decyduje, które nazwy program pokazuje.
3. **Litery opcji należą do języka**, bo się powtarzają: `C` to Cofaj albo Close. `_C` jest
   zawsze angielskie. Narzędzia znają tylko polskie litery. `PromptChoices` przekłada angielską
   po miejscu w nawiasie kwadratowym, więc tłumaczenie musi zachować kolejność opcji.
4. **Teksty w kodzie są po polsku**, a `core::text` ma słownik angielski, bez Qt. `Message` niesie
   obie wersje. `msg()` sprawdza format podczas kompilacji i tłumaczy teksty programu, ale nigdy
   `std::string`, bo to nazwy z rysunku.
5. **Brak tłumaczenia wykrywa test**, który czyta źródła narzędzi i komunikaty okna.
6. **Rysunek nie zależy od języka**: nazwy warstw, bloków i stylów zostają.

## Konsekwencje

- Etap 2 to menu, panele i okna, etap 3 podpowiedzi, komunikaty skryptów i błędy plików. Do tego
  czasu te teksty są po polsku także w wersji angielskiej.
- Pytania skryptów zostają w języku ich autora.
