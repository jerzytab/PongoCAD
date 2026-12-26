# ADR 0090: User coordinate system

- Status: accepted
- Date: 2026-12-23

## Context

A building that stands askew on a map is hard to draw when lengths, angles and Ortho follow only the axes of the world. AutoCAD has the UCS for this. PongoCAD is 2D, so a UCS is only an origin and a direction of the X axis.

## Decision

1. Objects always keep world coordinates. The UCS changes how the user gives and reads them; tools get world points as before.
2. The UCS belongs to the drawing (`Document::ucsState()`), is changed by a command that can be undone, and is saved in `.pongo` since schema 45. The last ten systems, for the option Previous, are not saved.
3. `Document::ucs()` gives the system of the current space. Sheets have only the world system.
4. Typed input is converted in one place, `applyTypedInput()`. `*x,y`, `@*dx,dy` and `@*d<a` are of the world.
5. A typed direction is turned by the UCS before a tool gets it, so tools keep directions of the world too.
6. Tools that take a width and a height (rectangle, rectangular cloud, rectangular array) lay them along the UCS. Otherwise a typed size would not be the size drawn.
7. Scripts in Python and the AI chat stay in world coordinates.

8. Systems can be saved under names (`UcsState::named`, in the same schema 45). The toolbar "UCS" has a list with the current one; the label below the view cube and a right click on the icon of the axes open the same choice as a menu.
9. "Rotate around X" and "around Y" of AutoCAD are 3D. In their place the direction of the X or the Y axis is shown with a point.
10. `PLAN` ("Current UCS" on the toolbar) turns the view until the X axis is level. The view turns by any angle (`Viewport::turnTo()`), keeps it when zooming. The selection window and the window of STRETCH are level on the screen: objects are turned to the window, not the window to the objects.
11. New linear dimensions, texts, tables, leaders, hatches and inserts take their direction from the UCS; the tools add its angle, and rotations in dialogs are counted from its X axis. A dimension remembers the X axis it was drawn along (`Dimension::level`, schema 46), because its text has to be read from below in that system, not in the world. A block made in a turned UCS is upright inside.
12. The Properties palette and LIST show coordinates and directions of the UCS. The rows keep directions of the world; only their text is converted.
13. DXF keeps the current system (`$UCSORG`, `$UCSXDIR`, `$UCSYDIR` and the active VPORT), the named ones (table UCS) and `Dimension::level` (group 51, with the opposite sign). When reading, the header decides about the current one, as every version has it. A system that is not in the plane of the drawing is left out and named in the report of the import. libdxfrw knows only the header, so the rest is in `DxfUcs.cpp`.
14. The turn of the view belongs to the drawing (`Document::viewRotation()`, schema 47; in DXF group 51 of the active VPORT, with the opposite sign). No command sets it, as with the current space: it is how one looks at the drawing, not what is in it. The place and the zoom are not kept: an opened drawing is shown whole, and the VPORT in DXF is written so that other programs do the same. While a block is edited the turn is not kept.

## Consequences

- Horizontal and vertical constraints are of the world.
- Turning the view counts as a change of the drawing, so closing it asks about saving. It cannot be undone.
- 3D options of AutoCAD (Z axis, X, Y, Face, View) are left out.
