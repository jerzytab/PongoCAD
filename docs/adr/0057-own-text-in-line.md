# ADR 0057: Własny opis w linii

- Status: przyjęty
- Data: 2026-12-22

## Kontekst

Na mapie zasadniczej prawie każdy przewód ma w linii średnicę, na przykład „w100” albo
„k800/1200”. Po [ADR 0056](0056-marks-in-linetypes.md) tekst był stałą częścią rodzaju linii,
więc każda średnica wymagała skryptu.

## Decyzja

1. **Inny opis to inny rodzaj linii.** Z „BDOT w” powstaje „BDOT w100”, gdy jest pierwszy raz
   potrzebny. Drugi przewód z tym samym opisem używa tego samego rodzaju. Dzięki temu pliki
   `.mcad` i DXF się nie zmieniają, a AutoCAD widzi zwykły rodzaj linii z tekstem.
   Odrzucone: opis trzymany przy obiekcie, bo w DXF i tak trzeba by go zamienić na rodzaj linii.
2. **Przerwa w linii dopasowuje się do tekstu**, z takim samym marginesem jak wcześniej.
   Dalsza część wzoru się przesuwa.
3. **Przy rysowaniu znaku** z Biblioteki jest opcja Opis (O), między jednym znakiem a drugim.
   Opis zostaje dla następnych znaków aż do końca polecenia. Działa też dla tekstu w środku
   znaku powierzchniowego.
4. **We właściwościach** jest pole „Opis w linii”, gdy każdy z zaznaczonych obiektów ma w linii
   tekst. Zmienia tylko te obiekty. Skrypty mają to samo pod nazwą `line_text`.
5. Znaki, których nie może mieć nazwa w DXF, zastępuje w nazwie rodzaju linii `_`. Sam opis
   zostaje bez zmian.

## Konsekwencje

- Lista rodzajów linii rośnie z każdym nowym opisem, a nieużywane zostają.
- Opis zastępuje cały tekst, więc przy przewodzie projektowanym wpisuje się „w100 proj.”.
- Gdy wzór ma kilka różnych tekstów, zmienia się pierwszy z nich.
