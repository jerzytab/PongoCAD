# ADR 0067: Język programu i komend

## Status

Przyjęta. Etapy 1 i 2 z 3: komendy, konsola, menu, paski, panele, okna i podpowiedzi.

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
6. **Zapisany rysunek nie zależy od języka**: nazwy warstw, bloków i stylów zostają. Od języka
   zależą tylko nazwy nadawane nowym rzeczom: `Rysunek1`/`Drawing1`, `Warstwa1`/`Layer1`,
   `Układ1`/`Layout1` i startowe warstwy. Warstwa „Podkład” ma stałą nazwę, bo program po niej
   poznaje podkłady.
7. **Teksty okien** przechodzą przez `tl()`, a nie `tr()` z Qt, bo ten sam słownik służy konsoli
   i narzędziom bez Qt. Nie wolno ich trzymać w stałych globalnych, bo te powstają, zanim znany
   jest język. Test otwiera okna po angielsku i szuka w nich polskich tekstów.

## Konsekwencje

- Etap 3 to komunikaty skryptów, błędy plików i paczek. Do tego czasu są one po polsku także
  w wersji angielskiej.
- Pytania skryptów zostają w języku ich autora.
