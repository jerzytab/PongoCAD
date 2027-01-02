# ADR 0173: Details seen from afar

## Status

Accepted.

## Context

Drawings from elsewhere have symbols of hundreds of lines and contours with a vertex every few centimetres. Seen whole, most of it is smaller than a pixel, but all of it was drawn.

## Decision

1. **Polylines leave out vertices closer than 0.7 pixel** to the one drawn before. Arcs begin and end at their own vertices.
2. **Of the parts of a block that are smaller than a pixel, one is enough in each pixel**, for each layer and colour. It is drawn as a line of about a pixel, as alone it could
   be too small to be seen. Points, pictures and attributes are always drawn.
3. **What to leave out is found once for a block**, not for every insert (`model::CoarseBlocks`), and kept for one picture. Looking through the parts of each insert cost more than it
   saved. Scales are rounded down to steps of √2, so that inserts of similar sizes share the list.
4. **Paper gets everything.** Printing and PDF are as they were.

## Consequences

Release, 1600×900, the whole drawing drawn again:

| Drawing | Before | After |
|---|---|---|
| 5000 inserts below a pixel, 300 parts each | 890 ms | 13 ms |
| 5000 inserts of 9 pixels, 300 parts each | 910 ms | 233 ms |
| 200 contours of 5000 vertices | 252 ms | 38 ms |

- Dense polylines are one pixel wide. Before, their short pieces lay over one another and made them look thicker.
- Polylines with a width or a dashed linetype still have all their vertices.
