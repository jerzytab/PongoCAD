# ADR 0019: Schowek, szyk, rozciąganie i dopasowanie

## Status
Przyjęta.

## Kontekst
Obiekty trzeba przenosić między rysunkami, a te mają własne tabele warstw,
rodzajów linii, stylów i bloków. Id z jednego rysunku nic nie znaczą w drugim.

## Decyzja
1. **Zawartość schowka to mały `Document`** z kopiami obiektów i tylko tymi tabelami,
   których używają (`copyOfObjects`). Do schowka systemowego trafia jako JSON formatu
   `.mcad`, więc działa między oknami programu i przechodzi te same kontrole co plik.
2. **`PasteCommand` dopasowuje tabele po nazwie.** Definicja z rysunku docelowego
   wygrywa; brakujące są dodawane i znikają przy cofnięciu. Wyjątkiem są rodzaje
   linii, których tabela tylko rośnie. Dodana warstwa jest widoczna i odblokowana.
3. **Narzędzia nie znają Qt.** Kopiowanie idzie przez `ToolHost::copyToClipboard`,
   a wklejane obiekty czekają w `ToolSettings::pasted`.
4. **Szyk to zwykłe kopie**, bez związku z oryginałem. Najwyżej 100 000 nowych obiektów.
5. **ROZCIĄGNIJ** zawsze pyta o okno. Przesuwa punkty w oknie; okręgi, elipsy, teksty
   i bloki całe, według środka lub punktu wstawienia. Łuk zachowuje strzałkę.
6. **DOPASUJ** przenosi warstwę, kolor i linię, a między obiektami tego samego rodzaju
   także styl tekstu, wymiaru lub kreskowania. Gdy zaznaczono kilka obiektów, to one
   są celem, a wskazuje się wzorzec.

## Konsekwencje
- Rzutni nie da się skopiować do schowka.
- Inne programy nie odczytają obiektów ze schowka.
- Po zmianie oryginału szyk trzeba zrobić od nowa.
- Podgląd pokazuje najwyżej 2000 kształtów.
