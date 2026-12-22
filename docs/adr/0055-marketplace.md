# ADR 0055: Marketplace na zwykłym repozytorium Git

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Paczki ([ADR 0052](0052-packages.md)) można dodać z dysku. Teraz mają być dostępne z programu:
do przejrzenia, pobrania i aktualizacji. Własny serwer z kontami i bazą danych to dużo pracy
i stałe utrzymanie.

## Decyzja

1. **Marketplace to publiczne repozytorium na Gitei**, `jerzytab/MicroCAD-Marketplace`: folder
   `packages` z plikami `.mcpack` i spis `index.json`. Program czyta zwykłe pliki, więc nie
   potrzebuje kont ani API. Nową paczkę zgłasza się przez pull request, a właściciel
   repozytorium decyduje o przyjęciu.
2. **Spis robi skrypt `zrob_spis.py`** z tamtego repozytorium, z samych paczek. Jest w nim opis,
   nazwy symboli i skryptów, wielkość i suma SHA-256 pliku. Dzięki nazwom można szukać symbolu
   przed pobraniem paczki.
3. **Spis nie podaje adresów.** Plik zawsze leży w `packages/<identyfikator>.mcpack`, więc zły
   wpis nie skieruje programu na inny serwer.
4. **Pobrany plik musi zgadzać się ze spisem**: wielkością, sumą, identyfikatorem i wersją. Potem
   przechodzi te same testy co plik z dysku, a skrypty wymagają zgody
   ([ADR 0051](0051-python-automation.md)). Uszkodzony wpis spisu pomijamy, reszta działa.
5. **Tylko https**, bez przekierowań na inny serwer, z ograniczeniem wielkości. Wyjątkiem jest
   ten sam komputer, do testów.
6. **Program łączy się z siecią tylko po otwarciu okna** Marketplace. Nie wysyła nic poza
   samym zapytaniem o plik: żadnych ciasteczek, danych o użytkowniku ani wersji programu.
   Dlatego też nie sprawdza aktualizacji sam przy starcie.
7. **Aktualizacja to wyższy numer wersji od tego samego autora.** Paczkę innego autora o tym samym
   identyfikatorze można zastąpić tylko osobnym przyciskiem.

8. **Jedno okno na wszystko, co dotyczy paczek**, ułożone jak wtyczki w QGIS: z lewej kategorie
   (Wszystkie, Zainstalowane, Niezainstalowane, Do aktualizacji, Dodaj z pliku), obok lista i opis.
   Tu się instaluje, aktualizuje i odinstalowuje paczki, także własne z pliku. Panel Biblioteka
   służy tylko do wstawiania symboli. Bez internetu okno nadal pokazuje zainstalowane paczki.

## Konsekwencje

- Dochodzi moduł Qt Network, a paczka ZIP programu zawiera `Qt6Network.dll` i wtyczki TLS.
- Suma kontrolna chroni przed uszkodzonym lub podmienionym plikiem paczki. Nie chroni przed kimś,
  kto może zmieniać całe repozytorium, bo zmieni też spis. Do tego trzeba by podpisów.
- Pole autora jest zwykłym tekstem. Czy paczkę zmienia jej autor, sprawdza osoba przyjmująca
  pull request.
- Adres można zmienić ustawieniem `library/marketplace`, na przykład na repozytorium firmy.
- Nie ma ocen, płatności, kont ani obrazków w spisie.
