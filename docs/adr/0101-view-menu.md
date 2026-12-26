# ADR 0101: The View menu without 3D

## Status

Accepted

## Context

Most of the View menu was greyed out: orbits, cameras, 3D views, visual styles and rendering of AutoCAD, but also things
a 2D program needs, such as zooming to a window.

## Decision

- Everything of 3D is gone from the menu, and so are SteeringWheels, ShowMotion and the second preview. The list of
  toolbars has only those that exist.
- `ZOOM` asks for two corners, or Extents, Previous or Object; Enter alone shows everything, as the command did before.
  Its parts are also commands of their own. They and `PAN` leave a running command as it is.
- The corners of a zoom window do not snap and do not follow Ortho. The window is level on the screen, also when the view
  is turned.
- The canvas remembers the last 30 views, also of the model in an open viewport. Turns of the wheel in a row are one.
  They belong to an open drawing and are not saved.
- `PAN` moves the view with the left button until Esc. It only told about the mouse wheel before.
- Named views (`Document::namedViews()`) keep a space, a centre, a size and a direction. Saving them can be undone,
  showing one cannot. They are in `.pongo` since schema 52, and those of the model in the table VIEW of DXF. DXF does not
  tell which layout a view of paper space is of, so those are left out.
- A view of a removed layout stays in the document for undo, but is not shown or saved.
- `MVIEW` can add two, three or four viewports at once, as one step for undo, with 5 mm between the frames.
- There is one `REDRAW`, also under the name `REGEN`: the screen follows the drawing by itself.

## Consequences

- The model cannot be divided into several viewports on the screen, as VPORTS of AutoCAD does there.
- Named views do not remember states of layers.
