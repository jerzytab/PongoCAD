# ADR 0040: Layers frozen in a viewport

- Status: accepted
- Date: 2026-12-22

## Context

Viewports on a sheet always showed the same layers. The layer list lacked the icon with which AutoCAD freezes a
layer only in the current viewport.

## Decision

1. **A list in the viewport.** `SheetView::frozenLayers` is sorted numbers of layers. It changes together with the
   viewport by an ordinary command, so undo, copying and deleting a viewport work without separate code.
2. **Drawing.** `EntityPainter` skips these layers inside the viewport. The screen, the preview, PDF and the printer
   use the same code. The model and other viewports do not change.
3. **The current viewport** is the one opened with a double click, or the only selected object if it is a viewport.
   Without it the icon on the list is grey, and a click explains in the command line what to do.
4. **The layer list** got a fourth icon. Changes come in after the list is closed, like the others (ADR 0039).
   Choosing a layer name inside an open viewport changes only the current layer and does not move the viewport
   itself.
5. **PONGO**: the field `frozen_layers`, schema 20 only when needed. Numbers of deleted layers are skipped when
   reading, and a new layer does not get them.
6. **DXF**: groups 331 of the VIEWPORT object with handles of layers, before group 90.

## Consequences

- In AutoCAD a layer can also be frozen on the sheet itself. We do not have this, so this information is lost when
  reading DXF.
- The colour, linetype and lineweight of a layer in single viewports came later, in
  [ADR 0070](0070-layers-in-viewports.md).
- LAYERP does not take back freezing in a viewport; UNDO does.
