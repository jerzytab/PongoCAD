# ADR 0035: OBWIEDNIA i styl wydruku warstw w DXF

- Status: przyjęte
- Data: 2026-12-22

## Kontekst

OBWIEDNIA była w menu bez działania, choć KRESKOWANIE umie już znaleźć obszar
wokół punktu. Kontrola (AUDIT) w AutoCAD-zie zgłaszała też w naszych plikach DXF
brak stylu wydruku na każdej warstwie.

## Decyzja

1. OBWIEDNIA korzysta z `HatchBoundary`. Podgląd liczy krzywe z dokładnością
   rysunku, kliknięcie z dokładnością `Fine`, bo wynik bywa mierzony. Teksty nie
   są tu wyspami, inaczej niż przy kreskowaniu.
2. Wynik to polilinia na każdy obrys albo jeden region z otworami. Wyspy można
   wyłączyć. Oba ustawienia są pamiętane do zamknięcia programu.
3. Obrys leżący na elipsie lub splajnie różni się od niej o mniej niż da się
   zmierzyć, ale łuki przecinały się wtedy wiele razy i kolejny obszar się nie
   zamykał. W `PlanarGraph` boki biegnące razem są teraz cięte tylko w swoich
   końcach, a nie w pozornych przecięciach.
4. libdxfrw wpisuje warstwom styl wydruku `F`, ale samego stylu nie zapisuje.
   Dopisujemy słownik `ACAD_PLOTSTYLENAME` ze stylem `Normal`, tak jak AutoCAD.

## Konsekwencje

- Poprawka przecięć działa także dla kreskowania, regionów i odsunięcia.
- Obrys nie jest zespolony z obiektami, z których powstał, tak jak w AutoCAD-zie.
- Konsolowa wersja AutoCAD-a nie ma polecenia BOUNDARY, więc wyniku nie
  porównano z nim bezpośrednio.
