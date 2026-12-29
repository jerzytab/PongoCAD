# ADR 0078: Two values with one grip

- Status: accepted
- Date: 2026-12-23

## Context

AutoCAD has XY parameters, a corner that changes a width and a height, and polar ones, an end that changes a length and an angle.
Both have two values with names, limits and sizes of their own.

## Decision

1. **There is no new kind of parameter.** A pair is two ordinary ones next to each other, the first with `joined`: two lengths across each other, or a length and a turn
   around its start. Limits, sizes, lists, Properties, scripts and saved values work as for any other parameter.
2. **`BlockBehavior::partnerOf()` decides whether they are a pair**, by their places and directions, not just the flag. When one is removed or changed on its own, the other keeps working
   with a grip of its own. `turnOf()` is the same for a length that turns.
3. **`BlockGrip::Kind::Pair`** is the grip of both; `gripOf()` says where it was drawn.
4. **An action follows one value or both.** In BACTION the user clicks the width, the height or the slanting line for both, which adds the action to each of them.
5. **A length that turns**: what it stretches turns as a whole, as in AutoCAD's polar stretch. What it moves goes with the end and keeps its direction. The turn has actions for objects that only turn.
6. **Arrays along a width and a height make rows and columns.** Any two lengths that repeat the same object do so.
7. **In DXF a pair is one parameter**, `BLOCKXYPARAMETER` or `BLOCKPOLARPARAMETER`, and equal actions of a width and a height are one action. Angles are counted from the X axis there, from the drawn line here.
8. **The drawing file** needs schema 41 only when a block has a pair.

## Consequences

- The width and the height cannot scale objects: AutoCAD scales them unevenly, and its DXF does not say along which axis.
- That an action follows only the width is group 280 = 1, only the height 2. This comes from the description of the format in LibreDWG; no sample of AutoCAD has it.
- Blocks with constraints are still read as ordinary ones ([ADR 0079](0079-tables-of-blocks.md) added tables of properties). So are polar parameters with a plain stretch.
- XY parameters of AutoCAD can have grips at all four corners; here only the one that is pulled.
