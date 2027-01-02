# ADR 0171: Repeated shapes turned into blocks

## Status

Accepted.

## Context

Drawings from other programs, and from people who copy instead of inserting, have the same symbol drawn hundreds of times as loose lines. Changing it means changing every copy.

## Decision

1. **`REPEATS` finds the copies, shows them, and replaces the chosen ones in one step.** Nothing is changed before the user has seen the list.
2. **Two ways to say what a shape is.** With nothing selected it is a group of small objects that touch, drawn at least three times. With objects selected it is exactly those, so
   that a symbol standing on a pipe can be found too.
3. **Copies may be moved, turned and mirrored, not scaled.** Layer, colour, line style, hyperlink and own data must be the same, as an insert shows one block everywhere. Texts and
   inserts are not taken for mirrored ones.
4. **How it is found:** the object of the shape there are fewest of is the anchor. Every object like it gives a place and a turn, and there all the others are looked for with the
   spatial index. Shapes are compared by the numbers that `COMPARE` uses ([ADR 0139](0139-comparing-drawings.md)), now in `Facts.hpp`.
5. **The inserts lie on the layer of the objects** when they share one, otherwise on the current one.

## Consequences

- A closed polyline drawn from another corner or the other way round is not recognised as the same.
- Annotative objects and lines without an end are left alone.
