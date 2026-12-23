# ADR 0070: Colour, linetype and lineweight of layers in single viewports

## Status

Accepted.

## Context

One model is often shown on a sheet several times, e.g. walls in grey under an installation and in black on the plan. Until now a layer could only be frozen in one viewport
([ADR 0040](0040-layers-frozen-in-views.md)); its colour, linetype and lineweight were the same everywhere.

## Decision

1. `SheetView::looks` holds a `LayerLook` for every layer that looks different in that view: colour, linetype and lineweight, each of them optional. A look that sets nothing is not
   kept. A setting left out follows the layer, also after the layer changes.
2. `Document::resolveEntityColor()`, `resolveEntityLinetype()` and `resolveEntityLineweight()` take the looks as an optional argument. `EntityPainter` passes those of the view it is
   drawing, so the screen, the printout and the PDF agree. The own colour, linetype or lineweight of an object still goes before those of its layer.
3. **The layer window** gets four columns "In viewport" when a viewport is open or selected on a sheet. A different setting has a blue background, one of the layer is dimmed.
   "As in the layer" in the menu removes the difference. On a sheet without a current viewport the window says how to get the columns.
4. Changes of layers and of the viewport made in the window are one undo step.
5. **MicroCAD file**: `layer_looks` of a viewport, schema 34. Drawings without them keep their older schema number.
6. **DXF**: as in AutoCAD, in the extension dictionary of the layer: records `ADSK_XREC_LAYER_COLOR_OVR`, `ADSK_XREC_LAYER_LINETYPE_OVR` and `ADSK_XREC_LAYER_LINEWT_OVR` with the
   handle of the viewport (group 335) and the value. libdxfrw knows nothing about them, so `DxfViewLayers` reads and writes them.

## Consequences

- Transparency and plot styles, which AutoCAD can also set for a viewport, are left out: MicroCAD does not have them. They are lost when reading DXF.
- LAYERP does not take back the looks in a viewport; UNDO does.
- The layer list on the toolbar shows and changes the settings of the layer itself.
