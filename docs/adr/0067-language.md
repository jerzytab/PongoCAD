# ADR 0067: Język programu i komend

## Status

Przyjęta.

## Kontekst

Program ma działać po polsku i po angielsku. W AutoCAD-zie język wybiera się przy instalacji,
a polska wersja przyjmuje angielskie nazwy tylko z podkreślnikiem.

## Decyzja

1. **Język to ustawienie** (Ustawienia → Język), działa od następnego uruchomienia. Oba języki
   są w programie od razu.
2. **Komendę wpisuje się w języku programu**, jak w AutoCAD-zie: po polsku `UTNIJ` albo `_TRIM`,
   po angielsku `TRIM` albo `_TRIM`. Skróty też należą do języka: `UT` albo `_TR`. Polskie są
   takie jak w polskim AutoCAD-zie, a gdzie ich tam nie ma, własne. Nazwa z drugiego języka
   nie uruchamia komendy, ale konsola podpowiada właściwą. W jednym języku żadna nazwa
   nie oznacza dwóch poleceń; pilnuje tego test. Między językami skróty się powtarzają (`E` to
   ELIPSA albo ERASE), więc powtarzana komenda jest pamiętana pod pełną nazwą. Kod programu zna
   komendy pod polskimi nazwami: `findCommand()` szuka
   w obu językach, a `findTypedCommand()` tylko tak, jak wolno wpisać.
3. **Litery opcji należą do języka**, bo się powtarzają: `C` to Cofaj albo Close. `_C` jest
   zawsze angielskie. Narzędzia znają tylko polskie litery. `PromptChoices` przekłada angielską
   po miejscu w nawiasie kwadratowym, więc tłumaczenie musi zachować kolejność opcji.
4. **Teksty w kodzie są po angielsku**, żeby mógł w nim pracować ktoś, kto nie zna polskiego.
   Polskie są w słowniku `core::text` (`Polish*.cpp`), bez Qt. Angielski tekst ma jedno polskie
   tłumaczenie i odwrotnie, bo słownik działa w obie strony: rysunek zapisany po polsku trzyma
   polskie opisy, np. rodzajów linii. Nazwy komend i litery opcji są w kodzie na razie polskie.
   `Message` niesie obie wersje. `msg()` sprawdza format podczas kompilacji i tłumaczy teksty programu, ale nigdy
   `std::string`, bo to nazwy z rysunku.
5. **Brak tłumaczenia wykrywa test**, który czyta źródła narzędzi i komunikaty okna.
   Drugi pilnuje, żeby w kodzie nie było polskich tekstów.
6. **Zapisany rysunek nie zależy od języka**: nazwy warstw, bloków i stylów zostają. Od języka
   zależą tylko nazwy nadawane nowym rzeczom: `Rysunek1`/`Drawing1`, `Warstwa1`/`Layer1`,
   `Układ1`/`Layout1` i startowe warstwy. Warstwa „Podkład” ma stałą nazwę, bo program po niej
   poznaje podkłady.
7. **Teksty okien** przechodzą przez `tl()`, a nie `tr()` z Qt, bo ten sam słownik służy konsoli
   i narzędziom bez Qt. Nie wolno ich trzymać w stałych globalnych, bo te powstają, zanim znany
   jest język. Test otwiera okna w obu językach i szuka w nich tekstów z drugiego.

8. **Błędy plików, paczek i skryptów** tłumaczy miejsce, w którym powstają (`core::text::shown()`,
   w modułach z Qt `said()`), bo potem mają już wstawione nazwy i liczby. Biblioteka `microcad`
   dla Pythona dostaje słownik razem z zadaniem i pyta go przez `say()`.

## Konsekwencje

- Pytania skryptów i opisy paczek zostają w języku ich autora. Tłumaczone są tylko domyślne
  pytania biblioteki `microcad` oraz Tak i Nie.
- Słowa z systemu i z Pythona (np. powód błędu zapisu) są w ich własnym języku.
