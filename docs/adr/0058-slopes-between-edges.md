# ADR 0058: Slopes, banks and dikes from two edges

- Status: accepted
- Date: 2026-12-22

## Context

The BDOT500 package ([ADR 0056](0056-marks-in-linetypes.md)) lacked a reinforced slope, an unreinforced slope, a flood bank and a dike. These signs cannot be drawn
with a linetype, because the length and spacing of the strokes depend on two edges at once.

## Decision

1. **One tool, two entrances.** The `SLOPE` command asks for the top and the bottom edge: an existing object or a drawn line. A sign from the Library works the same,
   but starts with drawing and gives the look of the package.
2. **Strokes follow the regulation.** Alternately a long one to the foot and a short one to the middle, every half of the average width of the slope. The spacing is
   slightly adjusted so that both ends get a long stroke. The edges may touch at the ends, run in opposite directions or be closed, as around a mound.
3. **The direction of strokes** is perpendicular to the top edge. At bends it changes gradually, so the strokes spread like a fan. A stroke that would cross its
   neighbour is skipped.
4. **A bank and a dike are two slopes.** After one slope the tool asks for the next at once.
5. **The strokes of one slope are one block**, "Skarpa 1", "Skarpa 2"... They are selected and deleted with one click, and `EXPLODE` gives ordinary lines. DXF
   needs nothing new.
6. **A picked edge stays as it was**, because it is often also the edge of a road or a parcel. Only edges drawn in the command get the look of the sign.
7. **A new kind of sign**, `slope`, in a block: the first polyline is the top, the second the foot, and the first line shows a stroke. A drawing with such a pattern
   has schema 28, others do not change.

## Consequences

- Strokes follow the edges since [ADR 0061](0061-slopes-that-follow.md).
- The blocks of slopes are visible in the list of blocks.
- One slope can have at most 5000 strokes. A longer one has to be divided.
