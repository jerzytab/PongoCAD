# ADR 0077: Scaling and alignment of blocks

## Status

Accepted. Adds to [ADR 0074](0074-parameters-of-blocks.md).

## Context

The arc of a door grows with its width, and a door belongs in a wall whichever way the wall runs. AutoCAD has a scale action and an alignment parameter for this;
without them its doors, nuts and toilets came in as ordinary blocks.

## Decision

1. **`BlockActionKind::Scale`** is an action of a length. Whole objects in its frame grow as many times as the length does, from the start of the length or from `BlockAction::base`.
2. **Order**: stretch, scale, move, copies of an array, turns, mirror images.
   What a length scales it does not stretch as well: the arc of a door ends in the frame that stretches the jamb.
3. **`BlockAction::angle`** turns the way things move: the leaf of a door gets longer across the width that is pulled. It comes from AutoCAD's blocks;
   BACTION does not ask for it, since a scale does the same.
4. **`BlockAction::spared`** holds the boxes of objects an action leaves alone though they are in its frame. AutoCAD lists objects for every action, and in its door
   the leaf lies in the frame of the arc. A box is enough to know the object again and moves with the block. Two objects of the same box, one of them listed, cannot be told
   apart, so such a block stays an ordinary one, with the look that the file shows.
5. **Other parameters in the frame of a scale only change their place**; their own lengths do not grow.
6. **`BlockBehavior::alignment`** is one line of the block, a point and a direction, without a name or a value: what it does is seen in the position and rotation of the insert.
7. **INSERT and the grip of the alignment** look for the nearest curve within the pickbox (`alignedInDrawing()`). The point gets onto the curve, the direction runs along it,
   and the body of the block is on the side of the cursor. With the cursor right on the curve, by object snap, the block turns as little as possible.
8. **Tools learn the reach from the canvas** (`Tool::setPickReach()`), because a preview has no host to ask.
9. **The drawing file** needs schema 40 only when a block has a scale, an angle, objects left alone or an alignment.
10. **DXF** has `BLOCKSCALEACTION`, `BLOCKALIGNMENTPARAMETER` and `BLOCKALIGNMENTGRIP`. AutoCAD keeps nothing of either in an insert.

## Consequences

- An object that is changed in the block editor gets another box, and an action that left it alone takes it from then on.
- Lines inside other blocks and underlays do not turn a block; neither do moving and copying.
- Blocks with several alignments, or one that lies across its line, are still read as ordinary ones. ([ADR 0078](0078-two-values-with-one-grip.md) added polar and XY parameters.) So are blocks with constraints or tables of properties.
