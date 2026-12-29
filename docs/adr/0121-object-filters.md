# ADR 0121: Filters of objects

## Status

Accepted

## Context

`QSELECT` chooses by type, layer and colour. AutoCAD has `FILTER` for several conditions at once, saved under a name.

## Decision

- A condition is **a property of the palette, a sign and a value**. The rows come from `describeSelection()`, so
  everything the palette shows can be filtered by, also tags of block attributes, with no second list of properties.
- An object without the property does not meet the condition, not even `≠`: a line has no radius that differs from 50.
- Numbers are equal when they read the same with four decimals, as values are chosen from what the window shows.
- All conditions must be met, or one is enough. There are no nested groups with AND, OR and NOT as in AutoCAD; instead
  the result can be limited to the selection or added to it.
- Saved filters are in the **settings of the user, not in the drawing**, as in AutoCAD. So layers, styles and linetypes
  are kept by name, and values of the program in English.

## Consequences

- A filter with a layer that the drawing does not have finds nothing, and works again where there is one.
- Coordinates are of the current UCS, as in the palette.
- The properties of every object are described anew for each change in the window.
