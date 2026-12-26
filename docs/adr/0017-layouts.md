# ADR 0017: Layouts

## Status
Accepted — stage 8, part two (8b).

## Context
A drawing in the model has real dimensions. For plotting one needs a sheet that shows parts
of the model at a chosen scale together with a frame and labels. The existing tabs "Layout1"
and "Layout2" were dummies.

## Decision
1. **The space is an attribute of an object.** `Entity::space` says whether an object lies in
   the model or on the sheet of a layout. `Document` remembers the current space;
   `queryEntities()` and `computeExtents()` see only it, and `addEntity()` puts objects in it.
   So tools, OSNAP, grips and undo work on a sheet without separate code. Changing the tab is
   not a change of the drawing.
2. **The unit of a sheet is a millimetre of paper**, the origin lies in its lower left corner.
   Scale 1:50 means 1 mm of paper for 50 units of the model.
3. **A viewport (`SheetView`) is another kind of `EntityGeometry`**: a frame on the sheet, the
   centre of the view and the scale. It is selected by its frame. Resizing the frame does not
   move the model. A viewport can lie neither in the model nor in a block.
4. **The view in a viewport** is changed, after a double click, with the wheel and the middle
   button. Only the result goes to the drawing, as one undo step.
5. **`EntityPainter`** draws objects on the screen, in the preview, in viewports and on the
   plot. On paper lineweights are real and white becomes black. Frames of viewports are not
   plotted.
6. **Plotting** is `paintPage()` on a `QPdfWriter` or `QPrinter`. The model is plotted without
   a layout through a temporary viewport, fitted or to scale.
7. `.pongo` has `schema_version` 9 (`layouts`, `space`, the object `sheet_view`).
8. **DXF:** the first layout lies in ENTITIES, the next ones in blocks `*Paper_Space0…`.
   LAYOUT objects and missing fields of VIEWPORT, which libdxfrw does not know, we add and
   read ourselves, as with hatches (ADR 0013). Margins are written as 0, because AutoCAD
   counts coordinates from the printable area and we from the corner of the sheet.
9. **The order of layouts** is the order in the document. Their tabs are dragged with the mouse, as
   in AutoCAD: a blue mark shows the new place, Esc or a drop far from the row leaves them as they
   were. The model is always the first. A move is one undo step, and `.pongo` and DXF (group 71 of
   LAYOUT) keep it.

## Consequences
- Scales assume that the unit of the drawing is a millimetre.
- On a sheet one cannot snap to objects seen in a viewport, and a dimension drawn on a sheet
  measures millimetres of paper.
- Viewports are rectangular and not rotated; rotated and three-dimensional ones from DXF are
  skipped and listed in the report. The import also skips layouts without objects.
- The margin of a layout is not saved in DXF.
- A printer driver may cut off what lies outside its printable area.
