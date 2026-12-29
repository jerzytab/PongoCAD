# ADR 0004: Drawing the canvas with culling and a scene cache

- **Status**: Accepted
- **Date**: 2026-12-20

## Context

`CanvasWidget::paintEvent` drew the background, the grid and all objects of the document again with every mouse move, also those outside the screen. In addition:
- the selection was a vector searched linearly for every drawn object,
- the pen of objects was 1.35 px wide, which in Qt means the slow path of the full stroker,
- arcs were divided into 16–144 segments regardless of their size on the screen.

With 50 thousand objects (Release, 1600×900, `pongocad_ui_benchmarks`) one frame took 374 ms. With everything selected it took 1.6 s.

## Decision

1. **Culling**: we take objects with `Document::queryEntities(Viewport::visibleWorldBounds())` and draw grips only for visible objects.
2. **Pen of objects: cosmetic, 1 px.** The pens of the selection and of previews stay the same.
3. **Arcs** are divided into as many segments as needed to keep the chord error under 0.25 px at the current zoom (from 2 to 256).
4. **`core::model::SelectionSet`**: the order of adding plus a hashed set, so `contains` is O(1). It also has a revision.
5. **Scene cache**: the background, the grid, the objects and ordinary grips are in a pixmap. The key is: the pointer to the document, `Document::revision()`, `SelectionSet::revision()`, `Viewport::revision()`, the size, DPR, the visibility of the grid and of grips. Every frame draws only the overlays: the object under the cursor, the hovered or active grip, previews of tools, OSNAP, the ViewCube, the crosshair and dynamic input.

Revisions are counters increased with every change. So there is no need to invalidate the cache by hand or to compare `double`s.

## Consequences

Results in Release, 50 thousand objects, 1600×900:

| Frame | Before | After |
|---|---|---|
| Mouse move, whole drawing | 374 ms | 1.0 ms |
| Mouse move, everything selected | 1.58 s | 1.0 ms |
| Mouse move, zoomed in (~6% of the drawing) | 282 ms | 1.6 ms |
| Panning, whole drawing | 368 ms | 56 ms |
| Panning, zoomed in | 280 ms | 15 ms |

- **Change of look**: lines of objects are 1 px wide instead of 1.35 px. The highlight of the object under the cursor is drawn over the object, not under it.
- **Duty**: everything that changes the look of the scene must change one of the parts of the key. Changes of the document go through the methods of `Document`, which increase the revision. A new state of the canvas that affects the scene must be added to `SceneCacheKey`. Tests in `tests/ui/test_canvas_render.cpp` compare the cached picture with one from a new canvas.
- **Next**: when the view of the whole drawing is panned, the scene is still drawn again (56 ms). The next step may be to move the finished pixmap and draw only the uncovered strips. With 50 thousand selected objects panning is expensive because of the thick pens of the selection. AutoCAD limits the number of objects with grips in this case (GRIPOBJLIMIT).
