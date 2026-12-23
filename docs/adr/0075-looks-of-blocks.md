# ADR 0075: Looks of blocks

## Status

Accepted. The last part of dynamic blocks, after [ADR 0073](0073-lengths-of-blocks.md) and [ADR 0074](0074-parameters-of-blocks.md).

## Context

One symbol is often needed in several views: a door from above, from the front and simplified. As separate blocks they are hard to keep in step and to exchange.
AutoCAD has visibility states for this, and most of its sample blocks use them.

## Decision

1. **`model::BlockLooks`** in `BlockBehavior` has the name of the list, the place of its grip and the looks in order. The first look is that of new inserts and of the definition itself.
2. **An object knows which looks leave it out**: every look has a bit, `Entity::hiddenIn` is a mask of them. The mask goes with the object through copying, editing and undo.
   It allows 32 looks; a block with more is read from DXF as an ordinary one.
3. **The definition keeps all the objects**, so whatever saves, edits or rebuilds a block loses none. What draws, measures or explodes an insert skips those for which `BlockDefinition::hides()` is true.
   A variant (`withLook()`) has only the objects of its look, and works together with lengths and other values.
4. **The block editor** shows one look or all of them (`Document::shownLook()`). This is a way of looking: it is not undone and is no change of the block.
   Objects not shown cannot be chosen, so that nothing unseen is changed; BVMODE shows them faded. New objects belong to the look shown, or to all of them when all are shown.
   What replaces an object (trimming, joining) is seen where that one was. A new look begins as a copy of the one shown.
5. **Commands** are named as in AutoCAD: BVSTATE opens the window of looks, BVSHOW and BVHIDE move the selected objects in and out of the look, BVMODE shows the others.
6. **An insert** changes its look from the menu of its grip, in Properties, in a script (`parameters`) and in the window of INSERT. It keeps the look by name when the block changes.
7. **The drawing file** needs schema 38 only when a block has looks.
8. **DXF** has a `BLOCKVISIBILITYPARAMETER` that lists the objects of every state. In AutoCAD a state can also turn parameters and actions off.
   MicroCAD has no such thing, so a block that uses it is read as an ordinary one that looks right. A base point parameter at the base point is left out when read.
   Objects a DXF file marks as not seen (group 60) are no longer drawn in blocks without looks.

## Consequences

- Code that goes through `BlockDefinition::entities` to show something has to ask `hides()`.
- The grip of the list is put above the block when the looks are made; it cannot be moved in the editor.
- Parameters work in every look.
