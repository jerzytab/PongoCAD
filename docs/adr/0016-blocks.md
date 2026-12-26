# ADR 0016: Blocks

## Status
Accepted — stage 8, part one (8a).

## Context
A block is a named group of objects inserted many times. A change of the definition should
change all inserts, while operations on geometry (extents, picking, moving) have no access
to `Document`.

## Decision
1. **A definition is immutable and shared.** `BlockDefinition` (name, base point, objects)
   lives in a `std::shared_ptr<const …>`. An insert (`Insert`) is another kind of
   `EntityGeometry`: a pointer to the definition, a position, X and Y scale, rotation. So
   the geometry still does not know the document.
2. **The table of blocks in `Document`** makes sure that inserts have the definition from the
   table, like styles (ADR 0012, 0015). A change of a definition or a text style makes new
   definitions and swaps the pointers, also in nested blocks. The table is ordered so that
   a block stands after those it contains. `DefineBlockCommand` changes it.
3. **`partsOf()`** gives what an insert draws: ordinary objects in the coordinates of the
   drawing. Drawing, picking, OSNAP, TRIM/EXTEND (edges) and HATCH (boundaries) use it, so
   none of them knows the transformations of a block.
4. **Look as in AutoCAD:** objects on layer "0" take the layer of the insert, and the
   colour "ByBlock" its colour.
5. **Unequal X and Y scales** turn circles and arcs into ellipses, and arcs of a polyline into
   chains of arcs. A dimension in a scaled block shows the value of the definition.
6. **EXPLODE** gives back the objects with their own layers and colours, and nested blocks
   whole.
7. A block cannot contain itself, and a definition that draws over a million objects or is
   nested deeper than 64 times is refused. This protects against files in which a few lines
   expand into billions of objects.
8. `.pongo` has `schema_version` 8 (`blocks`, the object `insert`, the colour `byblock`).
9. **DXF:** we read and write BLOCK/INSERT. An array in an INSERT becomes separate inserts.
   Blocks `*D…` (pictures of dimensions) and sheets are skipped.

## Consequences
- Block attributes are not supported; the import report says how many were skipped.
- Texts in a mirrored block stay readable (like MIRRTEXT = 0), AutoCAD mirrors them.
- "ByBlock" works only for the colour; from DXF a "ByBlock" linetype and lineweight become
  "ByLayer".
- The pattern of a hatch is not skewed by unequal scales.
- A definition cannot be removed, renamed or edited in place. It is changed by EXPLODE and
  BLOCK again under the same name.
