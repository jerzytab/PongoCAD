# ADR 0118: The model in several parts of the screen

## Status

Accepted

## Context

Work on a detail of a large drawing meant zooming in and out all the time. AutoCAD divides the model into tiled viewports
(`VPORTS`), each with its own view. All of PongoCAD works on one canvas: tools, snaps, typing, the text editor.

## Decision

- There is still one canvas, in the part worked in. The other parts (`ModelPanes`) have only a view, i.e. a place, a zoom
  and a turn. The canvas paints them too, with their view put for a moment in place of its own, so they always show the
  same objects, selection, preview, walked layers and draft of the chat. Only the numbers beside the preview are left out.
- A click in another part exchanges the views and the places. The running command, the dragged grip and the snaps are kept
  in coordinates of the drawing, so they go on there. As in AutoCAD, this click gives no point.
- The wheel and the middle button work in the part under the cursor, without choosing it.
- A new part shows the same middle and the same height of the drawing as before, so dividing and going back to one part
  changes no view. The lines between the parts can be dragged.
- `VPORTS` and `VPORTS1` to `VPORTS4` do this in the model and add viewports to the sheet on a layout, with the same
  questions. A sheet always takes the whole space.
- The division belongs to the drawing. It is kept while another tab, a layout or the block editor is shown, and saved with
  the drawing (`.pongo` version 61): the frames in shares of the screen, and the area seen in each.
- Dividing the screen in another way is a change of the drawing, or it would be lost without a question. Looking around is
  not; what is seen is only noted when the drawing is saved. Neither can be undone.
- `NAMEDVPORTS` keeps divisions under names. They are ordinary data of the drawing: changing them can be undone, and
  `RENAME` knows them.
- In DXF both are records of the table `VPORT`, as in AutoCAD: those named `*ACTIVE` are on the screen, the first of them
  is the one worked in, and records with the same other name make a saved division.

## Consequences

- Divisions from DXF with a view from the side, more than 16 parts or parts that overlap are left out whole. The same
  goes for a damaged one in a `.pongo` file; the drawing opens in one part.
- A drawing in one part still opens with all of it in view.
- The turn of the view saved in the drawing is that of the part worked in, so a click in a part turned differently is a
  change of the drawing.
- A selection window begun in one part is given up after a click in another.
- The view cube is only in the part worked in.
- Of two drawings seen side by side, the one not worked on shows only one view.
