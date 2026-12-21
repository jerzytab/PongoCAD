# ADR 0005: Ikony CAD jako pliki SVG

- **Status**: Zaakceptowane
- **Data**: 2026-12-21

## Kontekst

Ikony są rysowane kodem w `CadIcons.cpp` (`QPainter` w siatce 20 jednostek). Trudno je poprawiać, a przy skalowaniu ekranu tracą ostrość. Interfejs przyjął wygląd JetBrains New UI, który używa ikon 16 px rysowanych liniami 1 px.

Ikony wyciągnięte z zasobów AutoCAD nie wchodzą w grę: należą do Autodesk i licencja AutoCAD nie pozwala ich rozpowszechniać.

## Decyzja

- Ikony narzędzi CAD rysujemy od zera jako SVG w `src/ui/icons/cad/`:
  - siatka 16×16, linie 1 px na półpikselach;
  - geometria `#CED0D6`, punkty charakterystyczne i wynik operacji `#548AF7`;
  - usuwane elementy `#DB5C5C`, znaczniki OSNAP `#E08855`.
- Pliki są wkompilowane jako zasoby Qt (`qt_add_resources`, `:/icons/cad/`).
- `CadIcons::icon()` szuka nazwy w `svgIconName()` i renderuje SVG przez `QSvgRenderer` w rozmiarze 1× i 2×. Identyfikatory bez pliku SVG rysuje dotychczasowy kod.

## Konsekwencje

- Program zależy od modułu Qt Svg (`Qt6Svg.dll` kopiuje CMake).
- **Zrobione:** paski Rysuj i Zmiana oraz menu OSNAP (51 ikon). Pozostałe ikony mogą przechodzić na SVG po kolei, bez zmian w kodzie poza dopisaniem nazwy w `svgIconName()`.
- **Narzędzie:** `opencad2d_ui_snapshot <katalog>` zapisuje arkusz ikon, także powiększony 4×, do przeglądu.
