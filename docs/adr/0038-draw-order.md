# ADR 0038: Draw order

- Status: accepted
- Date: 2026-12-22

## Context

Objects were drawn in the order of their numbers, that is of creation, and hatches always under the rest. An
object could not be brought to the front or used to cover others. ADR 0002 announced that the DRAWORDER command
would break the link "order = ID".

## Decision

1. **A key in the object.** `Entity::drawKey` says in which place an object is drawn; 0 means its own number.
   Objects that are moved exchange keys with those they pass, as in the SORTENTSTABLE of AutoCAD. So a new object
   always goes on top. The document still keeps objects by numbers, and the draw order comes from
   `DrawOrder.hpp`.
2. **Hatches** and viewports lie under everything as long as `Entity::ordered` is false. The first change of the
   order in a space writes down their current place, and from then on it counts as with other objects.
3. **DRAWORDER** has the options Above, Under, Front and Back (Enter = Back, as in AutoCAD). BRINGTOFRONT,
   SENDTOBACK, BRINGABOVE and SENDUNDER are our own names for the menu items.
4. **Blocks, copies and the clipboard** keep the mutual order of objects.
5. **PONGO**: the fields `draw_key` and `ordered`, schema 19, only when needed.
6. **DXF**: objects are written in draw order, so AutoCAD sees it without an extra table. A hatch that does not
   simply lie at the bottom gets the mark ORDERED in the application data. When reading, SORTENTSTABLE applies.

## Consequences

- A hatch in a DXF file without SORTENTSTABLE and without our mark still lies at the bottom, although AutoCAD
  draws it by its number.
- After writing to DXF and reading, objects have new numbers in draw order.
- The place of a viewport on a sheet is not written to DXF.
