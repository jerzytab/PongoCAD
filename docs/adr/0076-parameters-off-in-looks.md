# ADR 0076: Parameters turned off in some looks

## Status

Accepted. Adds to [ADR 0075](0075-looks-of-blocks.md).

## Context

The leaf of a door turns when seen from above. From the front there is nothing to turn, yet the insert still had the grip and the row in Properties.
AutoCAD can turn parameters and actions off in a visibility state, and many of its sample blocks use it.

## Decision

1. **`offIn`** is a mask of the looks, like `Entity::hiddenIn`, in `BlockParameter`, `BlockAction` and `BlockChoice`. A new parameter works everywhere.
2. **`BlockBehavior::workingIn(look)`** gives the behavior without the actions that are off. All that computes positions gets it, so nothing else has to know of the looks.
   The parameters stay in it, because values and grips go by their places.
3. **A value is kept, not used**: in a look where a parameter is off its value changes nothing, and it comes back with the look. There is no grip and no row in Properties; scripts still see all the values.
4. **The user chooses looks for whole parameters and lists**, in their windows. Single actions are turned off only in what comes from AutoCAD; MicroCAD keeps and respects that.
5. **The block editor** draws only what works in the look shown; BVMODE shows the rest faded. BACTION does not choose what is not drawn.
6. **A new look** takes over what is off from the one shown, just like the objects.
7. **BLISTGRIP** moves the grip of a list of sizes or of the looks. A click on its mark in the block editor starts it.
8. **The drawing file** needs schema 39 only when something is off.
9. **DXF** lists what works in every state (group 333). The frame of an action read from DXF has to agree with AutoCAD's list of objects only for the objects seen where the action works.

## Consequences

- To compute anything with the parameters of an insert, pass `workingIn(lookBit(block))`, not the behavior itself.
- Blocks with parameters MicroCAD does not have (polar, XY) are still read as ordinary ones. [ADR 0077](0077-scaling-and-alignment-of-blocks.md) added scaling and alignment. [ADR 0078](0078-two-values-with-one-grip.md) added polar and XY parameters.
