# ADR 0046: Edycja tekstu na rysunku i formatowanie fragmentów

- Status: przyjęty
- Data: 2026-12-22
- Zastępuje: ADR 0010 pkt 5 i ADR 0015 w części o formatowaniu MTEXT

## Decyzja

1. **Model**: `Text::runs` to fragmenty treści (bajty UTF-8) z własnym `TextFormat`:
   pogrubienie, kursywa, trzy kreski, indeks, czcionka, wysokość, kolor, szerokość,
   pochylenie i odstęp liter. Zwykły tekst nie ma fragmentów i działa jak dotąd.
   Wysokość fragmentu jest mnożnikiem, więc skalowanie obiektu jej nie psuje.
2. **Zawijanie**: `columnWidth` łamie wiersze przy rysowaniu, nie w treści. Łamiemy
   tylko na spacjach, bo tak robi AutoCAD (sprawdzone w wersji 2027).
3. **Szerokości**: pogrubienie to jeden zmierzony mnożnik na czcionkę zamiast drugiej tabeli.
4. **WTEKST**: dwa narożniki ramki, potem `ToolHost::editText()` otwiera edytor.
   Obiekt powstaje dopiero po zatwierdzeniu, jako jeden krok cofania.
5. **Edytor** (`TextEditor`) to `QTextEdit` nad płótnem, w skali widoku. Każdy znak niesie
   cały `TextFormat` we własności formatu Qt; wygląd jest z niego tylko wyliczany,
   więc otwarcie i zamknięcie niczego nie zmienia, a cofanie Qt działa samo.
6. **Koniec edycji**: OK, Ctrl+Enter, kliknięcie obok i każde inne polecenie zapisują;
   Esc pyta, jeśli coś się zmieniło. Tekst opróżniony znika.
7. **DXF**: jeden wiersz z samymi kreskami → TEXT z `%%u`, `%%o`, `%%k`; reszta → MTEXT
   z kodami. To, co ma cały tekst, trafia do niego, a nie do fragmentów.
8. **Format własny**: schemat 24, tylko gdy tekst ma fragmenty, szerokość ramki lub odstęp wierszy.

## Ograniczenia

- Tekst obrócony edytuje się poziomo, a dowolny kąt pochylenia edytor pokazuje jako
  kursywę (Qt nie ma innego). Na rysunku kąt jest dokładny.
- Nie ma: kolumn, numerowania, pól, ułamków piętrowych, justowania i osobnego
  wyrównania akapitów. Z DXF ułamek wchodzi jako „1/2”, reszta tych kodów przepada.
- Tabele, wymiary, odnośniki i atrybuty bloków mają nadal jeden format.
