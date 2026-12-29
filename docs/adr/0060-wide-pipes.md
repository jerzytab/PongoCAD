# ADR 0060: Wide pipes

- Status: accepted
- Date: 2026-12-22

## Context

The BDOT500 regulation says to draw the axis of a pipe when its diameter on the map is smaller than 1.5 mm. A wider pipe is drawn with both edges and a label between them.
At the scale 1:500 this is 75 cm in the field.

## Decision

1. **The option `Diameter (D)`** when drawing a pipe from the Library. It is given in millimetres, for example `1000`, and for a duct as height and width: `800/1200`. Zero
   removes the diameter.
2. **The diameter goes to the label** after its first word: `w` gives `w1000`, and `w proj.` gives `w1000 proj.`
3. **The program chooses the axis or the edges itself.** The limit is the height of the label in the sign, that is 1.5 mm.
4. **The edges are ordinary polylines, and the labels ordinary texts.** So all commands work on them and every CAD program opens them. The file needs no new schema.
5. **A label stands in the middle of a straight segment**, about every 50 mm of the map, so that it does not run onto an edge at a bend.
6. The edges of a planned pipe are dashed like its axis.

## Consequences

- The axis of a wide pipe does not stay in the drawing. Changing the diameter means drawing it again.
- The option is there for every line sign with a label in the line, also for cables, for which the regulation does not provide edges.
- In a package that makes signs smaller at other scales the limit shrinks together with the label.
- The ends of a pipe are open, as on the model picture.
