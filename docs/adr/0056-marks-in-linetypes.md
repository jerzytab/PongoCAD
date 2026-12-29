# ADR 0056: Texts and symbols in linetypes, and line signs

- Status: accepted
- Date: 2026-12-22

## Context

Besides point signs ([ADR 0054](0054-bdot500-point-signs.md)) the base map has pipes with a letter in the line, fences with dots, overhead lines with
arrowheads and areas with a fill. A linetype was so far only a list of dashes and gaps, and the Library could only insert blocks.

## Decision

1. **A linetype has marks.** Each lies in a fixed place of the pattern and is a text or a set of strokes, open or filled. The object is still an ordinary
   line: lengthening it draws more marks, and the lineweight, layer and scale work as before.
2. **A pattern with marks runs through the whole polyline** and does not start again on every segment. Overhead lines are an exception: arrowheads are measured
   from both ends of a span towards its middle.
3. **Texts in a line are always read from the bottom or from the right**, symbols keep to their side.
4. **A line or area sign is a block that is a pattern.** A block has a new trait: symbol, line, area, or area turned to the first side. So the format of a
   package does not change, and thumbnails and the index of the Marketplace work the same.
5. **Clicking a pattern in the Library draws** instead of inserting. The tool asks for points and makes ordinary objects: polylines with the look of the
   pattern, parallel edges, a hatch linked to the outline and what stands in the middle. It draws one sign after another, until Enter or Esc.
6. **DXF.** Texts are written like AutoCAD does, in the definition of the linetype. AutoCAD takes symbols only from separate shape files `.shx`, so we write them
   as small blocks `PONGO_ZNAK_…` along the line. The whole pattern is also in the extra data of the linetype, and PongoCAD skips these blocks when reading.
   AutoCAD accepts at most 12 dashes in a pattern, so of a longer one we write the repeating part, and the labels also as blocks.
7. **Schema 27 of the `.pongo` file**, only when a drawing has marks or patterns of signs. Other drawings also open in an older version.
8. **Scripts** got `define_linetype()`, own hatch patterns and the kind of sign in `define_block()`. The BDOT500 package is drawn by
   `docs/paczki/bdot500_liniowe.py`.

## Consequences

- The label in a line is fixed for a linetype. An own one, for example "w100", comes with [ADR 0057](0057-own-text-in-line.md).
- The kind of sign is set only by a script, not in the "Block Definition" window.
- Slopes, a bank and a dike, which need two different edges, came in [ADR 0058](0058-slopes-between-edges.md), and a gate, a wicket and a shelter in
  [ADR 0059](0059-gates-and-shelters.md).
- Parallel edges, for example of a noise barrier, are separate objects and have to be corrected together with the line.
- In another program symbols do not appear when a line from DXF is lengthened.
