# ADR 0002: Spatial index kept by `Document`, entities sorted by ID

- **Status**: Accepted
- **Date**: 2026-12-20

## Context

Snapping, hit tests and window selection went through all entities with every mouse move. With 50 thousand objects (the goal from `PLAN.md`) in a Release build a snap took about 9 ms per mouse move and a hit test about 3 ms. `Document::findEntity` and deletion were linear, and undoing "Erase" moved the restored objects to the end of the list (which changed the draw order).

The index must always agree with the document. The project has no observer mechanism yet, and every path of changes (commands, undo/redo, the future DXF import) goes through the methods of `Document`.

## Decision

1. **`core_index` depends only on `core_geometry`.** `SpatialIndex` is a hashed uniform grid over bounding boxes with a `std::uint64_t` key. Objects that cover more than 256 cells (or have infinite bounds) go to a separate list that is checked with every query.
2. **`Document` owns the index** and updates it in every method that changes entities. Outside it offers `queryEntities(BoundingBox)`, which returns candidates in draw order. Direction of dependencies: `core_model → core_index → core_geometry`.
3. **The index stores `searchBounds(geometry)`**, the box of the geometry extended by the snap points that lie outside the object (the centre of an arc).
4. **Entities are stored sorted by `EntityId`.** IDs only grow, so this is the order of creation and of drawing. `findEntity` uses a binary search, and `restoreEntity/restoreEntities` put an entity back in its place. Batch operations `removeEntities` / `restoreEntities` were added (one pass instead of O(n·k)).

## Consequences

- **Positive** (Release, 50 thousand objects, `pongocad_benchmarks`): snap about 9.2 ms → 2 µs per mouse move, hit test about 3 ms → 1.3 µs, `findEntity` 15 µs → 14 ns, deleting and restoring 1000 objects 68 ms → 1.8 ms. Undoing a deletion no longer changes the draw order.
- **Negative**: building a document with 50 thousand objects takes about 30 ms instead of about 5 ms (the cost of indexing). Batch building of the index can be added for the DXF import.
- **Limits**: the size of a cell is fixed (50 units). Drawings at a very different scale (e.g. kilometres or micrometres) give more candidates per query. The results stay correct, only the queries get slower. If needed, rebuilding the index with a cell size that fits the extent of the drawing can be added.
- **Future**: commands that change the draw order (DRAWORDER) will break the assumption "order = ID". The order will then have to be stored separately and `findEntity` switched to a map `EntityId → position`. (Done differently: [ADR 0038](0038-draw-order.md).)
