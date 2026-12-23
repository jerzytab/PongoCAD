# ADR 0061: Slope strokes that follow the edges

- Status: accepted
- Date: 2026-12-22

## Context

After a change of an edge the strokes of a slope ([ADR 0058](0058-slopes-between-edges.md)) stayed in the old place and had to be drawn again. Dimensions and hatches follow
objects since [ADR 0026](0026-associative-annotation.md).

## Decision

1. **The same mechanism.** `Links::slope` remembers the top and the bottom edge. After every change `followers()` computes the strokes again, in the same undo step. The
   preview while dragging works as for dimensions.
2. **Geometry finds the edges:** they are two objects between which exactly the same strokes would come out. This is how new slopes, copies and slopes from DXF are linked.
3. **The block keeps its name**, its contents change. When a copy uses it too, the changed slope gets a new block and the copy stays as it was.
4. **Breaking the link:** moving the strokes alone, deleting an edge or the property "Associative" = No. The strokes stay in the drawing.
5. **Lack of space for strokes** does not break the link. The previous ones stay, and the next change of an edge draws them again.

## Consequences

- The schema of the file does not change. An older version opens the drawing but skips the link.
- Slopes drawn earlier are not associative until the user turns on the property "Associative".
- Changes made by hand in the block of a slope disappear with the next change of an edge.
- When an edge is trimmed, the strokes follow the part that kept the identifier.
- In DXF we recognise a slope by the name of its block, so after a rename it does not link by itself.
