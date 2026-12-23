# ADR 0042: Layer states and fading of locked layers

- Status: accepted
- Date: 2026-12-22

## Context

Settings of layers (what is visible, what is locked, colours) change with the task, e.g. for drawing and for
plotting. There was also no sign that an object cannot be changed because its layer is locked.

## Decision

1. **A state** (`model::LayerState`) is a name, a description, the current layer and a copy of the table of layers. The
   drawing has a list of them (`Document::layerStates`), changed by `SetLayerStatesCommand`.
2. Layers are recognised by **numbers**, so renaming a layer does not break a state. This is why the number of a deleted
   layer that a state remembers does not return to use.
3. **Restoring** (`layersOfState`) neither adds nor deletes layers. One can choose which settings come back, and turn off
   the layers made later. The current layer is never frozen. The whole, together with changes on the list, is one undo
   step.
4. **LAYERSTATE** is a window with a list of states. It works on a copy of the list, and the changes enter the drawing
   after it is closed. It is unavailable while a block is edited.
5. **Files.** The native format has version 21, used only when the drawing has states. In DXF states are XRECORD records
   in the ACAD_LAYERSTATES dictionary, which belongs to the layer table; this is how AutoCAD 2027 writes them. libdxfrw
   does not know them, so `completeFile()` adds them and `layerStatesIn()` reads them.
6. **Fading.** The colour of objects on locked layers is halfway to the background, as with LAYLOCKFADECTL = 50. It applies
   only to the screen, not to plotting. LAYLOCKFADECTL toggles it.

## Consequences

- Layers frozen in viewports of a sheet do not belong to a state.
- States cannot yet be exchanged between drawings with a `.las` file.
- The degree of fading cannot be changed, and the toggle goes back to on after a restart.
- Layers frozen in viewports are now read from the handles that libdxfrw gives, not from the raw text. So names from older
  code pages do not create needless layers.
