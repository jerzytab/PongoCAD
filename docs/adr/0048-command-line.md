# ADR 0048: Wiersz poleceń i klawiatura

- Status: przyjęty
- Data: 2026-12-22

## Decyzja

1. **Klawiatura należy do rysunku**, a wpisywane litery widać w konsoli; podpowiedzi stoją tuż
   nad nią. Pole konsoli ma klawiaturę samo tylko po kliknięciu i oddaje ją po Enter, Esc albo
   gdy jest puste, a mysz wróciła nad rysunek. Gdy konsola jest zamknięta, litery są przy kursorze.
2. **Pytanie jest w wierszu wpisywania**: nazwa polecenia i to, o co teraz pyta. Do historii
   przechodzi razem z odpowiedzią. Pytanie poznajemy po dwukropku na końcu, a „Polecenie:”
   znaczy, że nic już nie jest pytane; narzędzia nadal mają tylko `ToolHost::prompt()`.
3. **Opcje** wyciąga z nawiasów `CommandPrompt::parse()`: „Nazwa (N)”, „pIon”,
   „Enter = koniec”. Można je kliknąć, wpisać klawisz albo początek nazwy.
4. **LINIA** ma Cofaj i Zamknij. Cofaj używa `ToolHost::undoLast()`, więc zdjęty odcinek
   nie zostawia śladu w historii cofania.

## Ograniczenia

- Punkty wskazane myszą nie są wypisywane w historii (tak jak w AutoCAD-zie).
- Pytanie dłuższe niż okno jest ucinane.
