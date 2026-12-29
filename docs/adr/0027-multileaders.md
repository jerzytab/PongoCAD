# ADR 0027: Reading MULTILEADER

## Status
Accepted. Adds to [ADR 0022](0022-leaders.md).

## Decision
1. **`DxfMultileaders` puts a text with a number in place of a MULTILEADER** before the file goes to
   libdxfrw, like `DxfAttributes` and `DxfTables`. The layer, colour, layout and draw order stay.
2. **Every arrow becomes a `geo::Leader`.** The first one gets the text if the drawing does not change
   by that. Otherwise the text stays a separate object in its place.
3. **A block label** becomes an insert of a block with attributes.
4. **Sizes go to a dimension style "Wielolinia <name of the style>"**, with a number when the object has
   sizes of its own.

## Consequences
- Saving to DXF makes LEADER and MTEXT, not MULTILEADER.
- Several arrows of one label are separate objects.
- A spline-shaped line becomes a polyline path. Own arrowheads and colours of lines are lost.
- Reading was checked on files written in the tests from the description of the format, not on a file
  from AutoCAD.
