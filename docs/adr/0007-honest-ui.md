# ADR 0007: Uczciwy interfejs: polecenie bez obsługi jest wyszarzone

- **Status**: Zaakceptowane
- **Data**: 2026-12-21

## Kontekst

Interfejs odwzorowuje AutoCAD: menu, paski i menu kontekstowe mają około 350 pozycji. Działało około 25. Pozostałe tylko wypisywały „Polecenie X zostało wywołane.”, a część udawała działanie (np. PROSTA rysowała zwykłą linię, SPLAJN pokazywał podpowiedź bez narzędzia). Strona startowa pokazywała przykładowe pliki, których nie było, a pasek stanu przełączniki bez skutku.

## Decyzja

1. **Jedna lista poleceń**: `tools::standardCommands()`. Obsługa polecenia jest rejestrowana tylko pod nazwą z katalogu (asercja w `registerCommandHandlers`). Nazwy używane w menu, które różnią się od katalogowych (ODSUŃ, UTNIJ, ZAOKRĄGLIJ, KRESKUJ, PRZEDŁUŻ, ZOOMZAKRES), są aliasami w katalogu.
2. **`MainWindow::bindCommand`**: każdy przycisk i pozycja menu, które uruchamiają polecenie, przechodzą przez tę funkcję. Jeśli polecenie nie ma obsługi (`isCommandAvailable`), kontrolka jest wyszarzona, ma podpowiedź „Wkrótce w MicroCAD” i nic nie robi. Gdy polecenie dostanie obsługę, kontrolka włącza się sama.
3. **Linia poleceń** odpowiada wprost: „Nieznane polecenie” albo „X: tego polecenia nie ma jeszcze w MicroCAD (wkrótce)”.
4. **Ukrywamy** to, czego nie da się sensownie wyszarzyć: przełączniki paska stanu bez działania (izometria, skale opisu, obszary robocze, izolowanie), karty układów (do etapu 8), przyciski konta i sklepu Autodesk.
5. **Strona startowa** pokazuje prawdziwą listę ostatnich rysunków z wyszukiwaniem i menu kontekstowym (otwórz, kopiuj ścieżkę, otwórz folder, usuń z listy).
6. Ikony mają własny wygląd wyłączony (32% krycia), bo automatyczna szarość Qt na jasnych ikonach na ciemnym tle była prawie niewidoczna.

## Konsekwencje

- Test `test_honest_ui.cpp` sprawdza, że każda kontrolka z poleceniem bez obsługi jest wyszarzona z podpowiedzią „wkrótce”, a żadna działająca nie ma tej podpowiedzi.
- Menu nadal pokazuje pełny układ AutoCAD-a. Użytkownik widzi, co jest w planach, ale nie da się kliknąć niczego martwego.
- Nowe polecenie wystarczy dopisać do katalogu i zarejestrować jego obsługę. Menu i paski włączą się same.
