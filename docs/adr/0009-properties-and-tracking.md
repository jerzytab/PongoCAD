# ADR 0009: PROPERTIES palette, QSELECT and object tracking

## Status
Accepted — closes stage 6.

## Context
Everyday work lacked: seeing and editing the values of an object, selecting objects by
type/layer/colour, and guiding the cursor from existing points (OTRACK, extension).

## Decision
1. **PROPERTIES** — the logic is in `tools` (`EntityProperties.hpp`), without Qt:
   `describeSelection()` gives rows (key, group, label, value or *VARIES*),
   `makePropertyChange()` turns an edit into a `ModifyEntitiesCommand`
   (one undo step; nothing changes → no command).
   `PropertiesPanel` (a dock on the right, Ctrl+1 / PR) only draws the rows;
   rebuilding after a change of the selection or the document goes through the event
   queue, so as not to delete the editor from which the change came.
2. The canvas reports `selectionChanged()` with the next paint when the revision
   of `SelectionSet` changed. Every change of the selection ends with
   `update()` anyway, so one place catches them all.
3. **QSELECT** — `tools::quickSelect()` with filters of type / layer (=, ≠) /
   colour (=, ≠), in the drawing or in the current selection; objects on hidden, frozen
   and locked layers are skipped.
4. **Tracking** — `core/snap/Tracking.hpp`, without Qt. A point is acquired after
   0.5 s of resting on an OSNAP point (again: it is released), at most 7 points,
   cleared when a command starts. Rays: 0/90/180/270° or polar angles (when F10
   is on); extension only from the free ends of straight segments. The
   intersection of two rays goes before a single one.
   Order: exact OSNAP → tracking → grid/ortho/polar.
5. FILLET also works on arcs and circles (a circle stays whole); FILLET/CHAMFER have
   the "Polyline" option for all corners between straight segments.

## Consequences
- Extension of arcs (along the circle) is further work; the "Parallel" mode is described in ADR 0045.
- New properties (e.g. the linetype in stage 7) take one row in
  `EntityProperties.cpp`; the panel does not change.
