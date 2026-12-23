# ADR 0005: CAD icons as SVG files

- **Status**: Accepted
- **Date**: 2026-12-21

## Context

Icons are drawn by code in `CadIcons.cpp` (`QPainter` in a grid of 20 units). They are hard to improve and lose sharpness when the screen is scaled. The interface adopted the look of the JetBrains New UI, which uses 16 px icons drawn with 1 px lines.

Icons extracted from the resources of AutoCAD are out of the question: they belong to Autodesk, and the AutoCAD license does not allow distributing them.

## Decision

- We draw the icons of CAD tools from scratch as SVG in `src/ui/icons/cad/`:
  - a 16×16 grid, 1 px lines on half pixels;
  - geometry `#CED0D6`, characteristic points and the result of the operation `#548AF7`;
  - removed elements `#DB5C5C`, OSNAP markers `#E08855`.
- The files are compiled in as Qt resources (`qt_add_resources`, `:/icons/cad/`).
- `CadIcons::icon()` looks for the name in `svgIconName()` and renders the SVG with `QSvgRenderer` at 1× and 2×. Identifiers without an SVG file are drawn by the existing code.

## Consequences

- The program depends on the Qt Svg module (CMake copies `Qt6Svg.dll`).
- **Done:** the Draw and Modify toolbars and the OSNAP menu (51 icons). The other icons can move to SVG one by one, with no change in the code besides adding the name to `svgIconName()`.
- **Tool:** `microcad_ui_snapshot <directory>` saves a sheet of icons, also magnified 4×, for review.
