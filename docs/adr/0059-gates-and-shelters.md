# ADR 0059: Gate, wicket and shelter

- Status: accepted
- Date: 2026-12-22

## Context

These are the last signs missing from the BDOT500 line and area package ([ADR 0056](0056-marks-in-linetypes.md)). A gate and a wicket have a real width, but their arcs
are always 3 mm on the map, and the fence is broken between the posts. A shelter has a square with a side of 1 mm in every corner.

## Decision

1. **Gate and wicket:** one picks two posts on the fence and the side of opening. Instead of the second post a width can be typed. The arc of a wicket is at the first
   post.
2. **The fence breaks by itself** when both posts stand on the same line. In a closed fence the shorter part disappears. Undo restores everything in one step.
3. **A gate is one block**, "OTOB brama 1", "OTOB brama 2"... The block is not scaled by the insert, because then the arcs would stretch too.
4. **Two new kinds of signs** in a block. `opening`: the first polyline stretches between the posts, and the rest keeps its size at the nearest post or in the middle.
   `area_corners`: what stands in the first corner of the outline goes to every one.
5. **The square of a shelter lies along both sides of the corner**, so at an angle other than a right one it is a parallelogram. A point on a straight side gets no
   square.
6. A drawing with such a pattern has schema 29. Others do not change.

## Consequences

- One picked line is broken. In a noise barrier, which has two parallel edges, the other has to be broken with `BREAK`.
- Deleting a gate does not close the gap in the fence.
