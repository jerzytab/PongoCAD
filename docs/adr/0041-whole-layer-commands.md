# ADR 0041: Merging, deleting and walking through layers

- Status: accepted
- Date: 2026-12-22

## Context

After ADR 0039 and 0040 five items in the layer tools menu were still grey.

## Decision

1. **LAYMRG and LAYDEL** are one tool (`LayerContentTools.cpp`). Layers are given by an object or by name, and before
   the change the program says how many objects there are and asks for consent (No by default). The change is made by
   `mergeLayers()` and `deleteLayers()` in `LayerCommands.hpp`; it also covers block definitions and is one undo step.
2. **Layer 0** always stays. The current one cannot be deleted but can be merged: the target then becomes current.
3. **COPYTOLAYER** copies to the same place (Enter) or by a vector. An unknown name creates a new layer.
   `freeLayerId()` gives it a number that no viewport remembers.
4. **LAYVPI** picks an object of the model through a viewport (`ToolHost::pickThroughView`) and freezes its layer in
   all other viewports, also on other sheets.
5. **LAYWALK** does not change the drawing: `EntityPainter::showOnly` shows the chosen layers whatever their state.
   Only closing the window without restoring the view saves the visibility of layers as one step.
6. The Polish names are our own; the English ones are those of AutoCAD (LAYMRG, LAYDEL, COPYTOLAYER, LAYVPI,
   LAYWALK).

## Consequences

- A block all of whose objects lay on a deleted layer stays empty.
- During the walk one can neither pan the view nor pick layers on the drawing.
- Saved layer states (LAYERSTATE) and fading of locked layers are still missing.
