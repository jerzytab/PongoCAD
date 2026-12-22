# ADR 0051: Automatyzacja w Pythonie

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

AutoCAD ma AutoLISP. MicroCAD ma dostać własne polecenia i skrypty: rysowanie z danych,
zmiany wielu obiektów naraz, zestawienia i przetwarzanie wielu plików.

| Język | Za | Przeciw |
|---|---|---|
| **Python** | powszechnie znany, biblioteki (Excel, CSV, obliczenia), PyCharm | trzeba go mieć zainstalowanego; nie da się go bezpiecznie odizolować |
| AutoLISP | gotowe skrypty z AutoCAD-a | trzeba napisać interpreter i setki funkcji; język mało wygodny |
| Lua | mała, łatwa do wbudowania | mało znana w CAD, mało bibliotek |
| JavaScript (Qt) | jest już w Qt | bez bibliotek Node, słabe narzędzia do poprawiania błędów |

## Decyzja

1. **Język: Python 3.11 lub nowszy**, ten zainstalowany u użytkownika. Dołączenie go do
   programu rozważymy razem z instalatorem.
2. **Skrypt działa w osobnym procesie** i rozmawia z MicroCAD-em wiadomościami JSON.
   Zapętlony skrypt można zatrzymać, a jego awaria nie zabiera rysunku. Nie trzeba też łączyć
   biblioteki Pythona z kompilatorem MinGW ani pilnować zgodności wersji. Podobnie działa nowe
   API KiCada. Pomiar między dwoma procesami Pythona 3.14: start 51 ms, jedno wywołanie
   ok. 0,04 ms, 100 000 linii w jednej paczce ok. 0,1 s. To czas samej wymiany wiadomości.
3. **Każda zmiana idzie przez `Command`**. Cały skrypt to jedno COFNIJ. Błąd lub zatrzymanie
   wycofuje wszystko, co skrypt zdążył zmienić.
4. **Nowy moduł `automation`** nad `core`, `io` i `tools`, bez okien, więc daje się testować
   bez uruchamiania programu. Okno dostarcza mu tylko pytania o punkt, liczbę i wybór obiektów.
5. **Moduł `microcad` w Pythonie** jest cienki, ma podpowiedzi typów i nazwy angielskie, jak
   w kodzie. Protokół ma numer wersji.
6. **Bezpieczeństwo.** Skrypt może tyle, co każdy program użytkownika. Dlatego:
   - nic nie uruchamia się samo z folderu rysunku ani z wnętrza pliku rysunku;
   - samodzielnie wczytuje się tylko folder skryptów użytkownika;
   - inny skrypt wymaga zgody, a po zmianie jego treści program pyta ponownie.

7. **Wczytywanie.** Plik `.py` przeciąga się na okno albo wybiera poleceniem SKRYPT.
   Program pokazuje, jakie polecenia plik dodaje, i pyta: *Zainstaluj* (kopia w folderze
   skryptów, dostępna po każdym uruchomieniu), *Tylko teraz* albo *Anuluj*. Nazwy poleceń
   odczytuje z drzewa składni, więc przed zgodą nic z pliku się nie wykonuje. Plik bez
   polecenia wykonuje się raz, od razu po zgodzie. Uruchamia się dokładnie ta treść, na
   którą była zgoda.
8. **Nazwy.** Polecenia wbudowane mają pierwszeństwo, także w podpowiedziach. Skryptu o zajętej
   nazwie program nie wczytuje i mówi dlaczego.
9. **Skrypt pracuje na kopii rysunku.** Do właściwego rysunku trafiają gotowe polecenia, dopiero
   gdy skrypt się skończy. Jeżeli rysunek zmienił się w tym czasie, zmian się nie wprowadza.
   Na czas pytań skrypt ma na płótnie własne narzędzie (`ToolKind::Script`): kończy je Esc, inne
   polecenie albo zmiana karty, a razem z nim kończy się skrypt.

## Przykład

```python
import microcad as mc

@mc.command("OTWORY", title="Rząd otworów")
def holes(count: int = 5, spacing: float = 20.0, diameter: float = 8.0):
    start = mc.ask_point("Pierwszy otwór")
    layer = mc.layers.ensure("Otwory", color="red")
    for i in range(count):
        mc.add_circle(start + (i * spacing, 0), diameter / 2, layer=layer)
    print(f"Wstawiono {count} otworów")
```

Gotowe pliki do wypróbowania: [otwory.py](../skrypty/otwory.py) z wymiarami i tabelą,
[tabliczki.py](../skrypty/tabliczki.py) z blokiem i atrybutami, [arkusz.py](../skrypty/arkusz.py)
z arkuszem i PDF oraz [folder_pdf.py](../skrypty/folder_pdf.py) z folderem rysunków.

## Etapy

1. **Skrypt od początku do końca** (zrobione). Przeciąganie pliku, zgoda, folder skryptów, własne
   polecenia z podpowiedziami, pytania o punkt, liczbę, tekst, opcję i obiekty, parametry
   w konsoli, odczyt, dodawanie, zmiana i usuwanie obiektów, warstwy, jedno COFNIJ, `print`
   i błędy z numerem wiersza, Esc.
2. **Okno parametrów** z sygnatury funkcji, zamiast pytań w konsoli.
3. **Okno „Skrypty”**: lista z poleceniami, włączanie, usuwanie, otwieranie w edytorze.
4. **Reszta rysunku** (zrobione). Wymiary, bloki z atrybutami, tabele, kreskowanie, wysyłanie
   obiektów w paczkach, arkusze z rzutniami, PDF i przetwarzanie wielu plików.
5. **Wygoda.** Uruchamianie z PyCharma na otwartym rysunku i nagrywanie czynności do Pythona.
6. **AutoLISP, jeśli będzie potrzebny.** Mały interpreter najczęstszych funkcji na tym samym
   API. Decyzja po etapie 4, na podstawie konkretnych plików `.lsp`.

## Arkusze i pliki

- **Jedno miejsce pracy naraz.** Wszystkie funkcje działają na bieżącym rysunku i jego przestrzeni.
  Zmienia się je blokiem `with`: `with mc.open_drawing(ścieżka):`, `with układ:`, `with mc.model:`.
  Obiekt z jednego rysunku użyty w drugim to błąd, bo ten sam numer oznacza tam inny obiekt.
- **Pliki otwiera, zapisuje i drukuje okno**, a moduł `automation` dostaje od niego gotowe funkcje
  (`ScriptFiles`). Sam nadal nie zna okien ani formatów plików.
- **Rysunki otwarte przez skrypt są niewidoczne** i nie trafiają do zakładek. Zmiany zostają w pliku
  tylko po `save()`.
- **Plików nie obejmuje COFNIJ.** Po błędzie lub Esc zapisane pliki zostają, a program podaje ich liczbę.
- **Ochrona przed stratą.** Skrypt nie zapisze pliku otwartego w MicroCAD-zie ani nie nadpisze pliku DXF,
  z którego część obiektów nie dała się odczytać.
- Ścieżki względne liczą się od folderu otwartego rysunku.

## Skutki

- Bez zainstalowanego Pythona automatyzacja nie działa, a reszta programu tak.
- API trzeba utrzymywać: istniejące skrypty nie powinny przestać działać po zmianach w programie.
- Proste obiekty (linie, okręgi, łuki, polilinie, punkty, elipsy, teksty) biblioteka zbiera i wysyła
  po 1000, a wcześniej wtedy, gdy skrypt o coś pyta. 20 000 linii w pętli to ok. 0,45 s w kompilacji
  Debug (pojedynczo było 2,4 s). Ich wartości sprawdza od razu Python, żeby błąd wskazywał właściwy
  wiersz skryptu.
- Wymiary, bloki, tabele i kreskowania idą pojedynczo, bo sprawdzić je może tylko MicroCAD.
- Wymiary i kreskowania trzymają się obiektów jak dodane ręcznie, także gdy skrypt zmieni te obiekty
  później.
- Linii odniesienia, splajnów, regionów i linii konstrukcyjnych skrypt nie doda; może je odczytać,
  przekształcić i usunąć.
