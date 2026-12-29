# ADR 0105: Donuts and wipeouts

## Status

Accepted

## Context

The Draw menu had nine greyed out entries. Five were 3D (box, cylinder, sphere, 3D polyline, helix). Multilines are drawn
more easily as polylines with a width. `BASE` sets the point by which a whole file is inserted, and we insert blocks,
which have one of their own.

## Decision

- All of those are gone from the menu. `DONUT` and `WIPEOUT` work.
- A donut is a closed polyline of two half circles with a width, as in AutoCAD, so nothing new is stored.
- A wipeout is a hatch with `cover` set, not a new kind of object: moving, grips, stretching and blocks work at once. It
  is painted in the color of the background, white on paper.
- Unlike other hatches it does not lie under everything else. It takes its place in the order of drawing.
- Its frame is seen on the screen and never printed.
- A click in it does not select what it hides.
- In DXF it is a real `WIPEOUT`. libdxfrw knows none, so `DxfWipeouts` changes the records before reading and after
  writing. Schema 55 of .pongo files adds `cover`, only when there is one.

## Consequences

- A hatch drawn over a wipeout is still under it until brought to the front, as hatches go to the ground by default.
- AutoCAD has no arcs in outlines of wipeouts, so circles become polygons in DXF.
- AutoCAD prints the frames unless its own setting `WIPEOUTFRAME` says otherwise; we do not write that setting.
- Inverted wipeouts, which hide what is outside, are not read.
