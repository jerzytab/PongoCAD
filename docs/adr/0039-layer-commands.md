# ADR 0039: Quick layer commands

- Status: accepted
- Date: 2026-12-22

## Context

Layers could be changed only in the LAYER window and in the list on the toolbar. The menu items Format → Layer
Tools were greyed out, and some had misleading names (freezing was labelled as locking).

## Decision

1. **Picking an object chooses the layer.** LAYMCUR, LAYOFF, LAYFRZ, LAYLCK and LAYULK are one tool in
   `LayerTools.cpp`. Turning off and freezing repeat the question until Enter and have the Undo option. Objects
   selected beforehand are handled at once and the command ends.
2. **The current layer.** As in AutoCAD: turning it off needs a confirmation (No by default), and it cannot be
   frozen.
3. **Locked layers** can be picked only in these commands (`ToolHost::pickEntityOnAnyLayer`), because otherwise
   they could not be unlocked.
4. **LAYISO turns off the other layers.** AutoCAD by default locks and fades them, and has turning off as a
   setting. We have no fading yet. When the current layer disappears, one of the isolated layers becomes current.
   LAYUNISO turns on only what the isolation turned off.
5. **LAYERP** uses `LayerHistory`: the window notes the table of layers after every change of the document (up to
   100 states). Going back does not touch objects, names or layers added later, and is itself a step that can be
   undone.
6. **The Polish names** are our own, and the English names of AutoCAD (LAYOFF, LAYISO…) work too. Of the Polish
   names of AutoCAD only WARIZO could be confirmed.

7. **The layer list on the toolbar** (`LayerCombo`): in the open list one clicks the bulb, the sun and the lock as
   many times as needed. The changes come in together after the list is closed, as one undo step; a current layer
   chosen along the way joins it. The colour square closes the list and opens the choice of colour. A frozen layer
   cannot be current. Objects on a hidden or locked layer lose the selection.

## Consequences

- The history of layers and the isolation are not saved in the file. After the drawing is opened again, layers
  that were off are turned on by LAYON.
- Entering and leaving the block editor resets the history of layers.
- The icon of freezing in the current viewport is added by [ADR 0040](0040-layers-frozen-in-views.md).
- Still without a handler: walking through layers, merging, deleting, copying to a layer, isolating in a viewport
  and layer states.
