# ADR 0043: Layers that are not plotted

- Status: accepted
- Date: 2026-12-22

## Decision

1. `Layer::printed` says whether a layer goes to the plot. On the screen, also on a sheet, it is always visible; only
   `EntityPainter` with `DrawStyle::printing`, used by plotting, PDF and the plot preview, skips it.
2. The printer icon in the Layer Properties Manager toggles it, as in AutoCAD. The drop-down list of layers does not have it,
   because AutoCAD does not have it there either.
3. A viewport on a layer that is not plotted still plots its contents; frames of viewports are never plotted.
4. DXF has it in group 290 of a layer and in bit 8 of saved states. The layer DEFPOINTS is never plotted after reading from
   DXF, as in AutoCAD.
5. The native format has version 22, used only when there is such a layer.
