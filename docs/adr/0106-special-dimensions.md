# ADR 0106: Arc lengths, ordinates, jogged radii and quick dimensions

## Status

Accepted

## Context

The Dimension menu had nineteen greyed out entries. Tolerance frames, inspection marks and jogs in linear dimensions belong
to drawings of machine parts, and overrides of a style are covered by the Properties panel and by styles.

## Decision

- Those four are gone from the menu. `DIMARC`, `DIMORDINATE`, `DIMJOGGED`, `QDIM` and `DIMCENTER` work.
- The first three are new kinds of `Dimension`, so that grips, blocks, annotation scales and following objects work at once.
  - `ArcLength` is laid out like an angle. Its line stays on the side of the arc, wherever the cursor is.
  - `Ordinate` keeps the origin it is counted from in `vertex` and its axis in `rotation`, so a later change of the
    coordinate system does not change its value. It follows only the point it shows.
  - `JoggedRadius` keeps the true centre, so the value stays true, and the centre shown in `vertex`.
- `QDIM` makes ordinary linear dimensions, which can then be edited one by one. `DIMCENTER` draws ordinary lines.
- In DXF they are what AutoCAD has: `ARC_DIMENSION`, `LARGE_RADIAL_DIMENSION` and a `DIMENSION` of type 6. libdxfrw knows
  only the last, so `DxfRoundDimensions` changes the records before reading and after writing.
- Schema 56 of .pongo files adds the three kinds, only when there is one.

## Consequences

- The sign of an arc length is always over the text, also when a file from AutoCAD has it before the text or none.
- An arc length of a part of an arc is read, but there is no command to make one.
- The lines of `DIMCENTER` do not follow the circle.
- Spacing, breaks, positions of texts, slanted extension lines, updating and reassociating are still to be done.
