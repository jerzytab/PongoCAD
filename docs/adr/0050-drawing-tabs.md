# ADR 0050: Kilka otwartych rysunków w zakładkach

- Status: przyjęty
- Data: 2026-12-22

## Decyzja

1. Każdy rysunek ma zakładkę, a pierwsza z nich to „Początek”. Pokazany rysunek leży w polach
   `MainWindow` (`document_`, `undoStack_` i sąsiednie), więc narzędzia i panele się nie zmieniły.
   Pozostałe czekają w `drawings_` razem z cofaniem, widokami, historią warstw i edytorem bloku.
2. Zmiana zakładki kończy trwające polecenie i edycję tekstu. Zaznaczenie nie jest pamiętane.
3. Program zaczyna od „Początku”, bez rysunku. NOWY i otwarcie pliku dodają zakładkę.
   Plik już otwarty jest tylko pokazywany; nie można też zapisać rysunku
   w pliku otwartym w innej zakładce.
4. ZAMKNIJ (Ctrl+F4) i ZAMKNIJWSZYSTKO pytają o zapis tylko zmienionych rysunków. „Anuluj”
   przerywa. Bez rysunków zostaje „Początek”, a polecenia wymagające rysunku są wyszarzone.
5. Automatyczna kopia jest osobna dla każdego rysunku i ma losową nazwę. Po awarii
   program proponuje przywrócenie wszystkich kopii.

## Ograniczenia

- Dwóch rysunków nie widać naraz (Kaskadowo, Sąsiadująco), a zakładek nie można przestawiać.
