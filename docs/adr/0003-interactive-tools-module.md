# ADR 0003: Narzędzia interaktywne jako klasy w module `tools`

- **Status**: Zaakceptowane
- **Data**: 2026-12-20

## Kontekst

Cała logika poleceń rysowania i edycji była w `CanvasWidget`: duży `switch` po `ActiveDrawTool` w obsłudze kliknięcia, drugi przy wpisywanych wartościach i trzeci przy rysowaniu podglądu. Stan narzędzia (`toolPoints_`, `offsetTargetId_`, `offsetDistance_`) był rozrzucony po polach widżetu. Takiego kodu nie dało się testować bez Qt, a każde nowe polecenie wymagało zmian w trzech miejscach pliku liczącego ponad 3000 linii.

Lista poleceń była powielona: tabela podpowiedzi w `CanvasWidget` i łańcuch `if` w `MainWindow::onCommandSubmitted`.

## Decyzja

1. **`tools::Tool` to maszyna stanów jednego polecenia.** Metody: `start`, `onPoint`, `onNumber`, `onKeyword`, `finish` (Enter), `cancel` (Esc) oraz `preview`. Narzędzia modyfikujące zaznaczenie zgłaszają `requiresSelection()`. Wtedy płótno najpierw zbiera zaznaczenie, a dopiero potem wywołuje `start`.
2. **`tools::ToolHost` to jedyna droga narzędzia do świata.** Daje dostęp do dokumentu (tylko do odczytu), zaznaczenia, `execute(Command)` przez `UndoStack`, komunikatów, wskazania obiektu i ustawień (`ToolSettings`). `CanvasWidget` implementuje go wewnętrzną klasą `ToolHostAdapter`, a testy używają atrapy.
3. **Podgląd to dane, nie rysowanie.** `ToolPreview` zawiera kształty w stylu gumki, ducha lub linii pomocniczej oraz etykiety zakotwiczone w punkcie świata z przesunięciem w pikselach.
4. **Moduł `tools` nie zależy od Qt.** Teksty komunikatów są w UTF-8 (`std::string_view`).
5. **Jeden katalog poleceń.** `tools::standardCommands()` służy zarówno do rozpoznawania wpisanego polecenia, jak i do podpowiedzi. `MainWindow` przypisuje nazwom akcje w mapie obsług.

## Konsekwencje

- **Pozytywne**: zachowanie wszystkich 13 narzędzi i parsera danych ma testy jednostkowe (`tests/tools/test_tools.cpp`). Nowe narzędzie to nowa klasa, bez zmian w `CanvasWidget`. `CanvasWidget.cpp` zmalał z ok. 3100 do ok. 1200 linii (rysowanie i nakładki są w osobnych plikach).
- **Negatywne**: `CanvasWidget` nadal obsługuje edycję uchwytami (grips) i zaznaczanie oknem poza systemem narzędzi.
- **Zachowane zachowanie**: komunikaty, kolejność kroków i semantyka wpisywanych wartości są takie jak przed zmianą. Dotyczy to też skalowania kursorem, gdzie współczynnik to odległość / 50. Pomyłki w tej semantyce poprawiamy osobnymi zmianami.
