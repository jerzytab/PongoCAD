# ADR 0138: Health of the drawing

## Status

Accepted

## Context

`AUDIT` found only objects without any size and exact doubles, and asked whether to delete all of them. What costs most
time is different: an outline that cannot be hatched because of a gap nobody can see, and lines drawn over each other.

## Decision

- `AUDIT` opens a window that stays beside the drawing and lists the problems by kind: without any size, doubles, partly
  covering each other, gaps, and lines or arcs that could be one. A click shows a problem in the drawing.
- Nothing is repaired without being asked: one problem, a whole kind, or everything. Each repair is one step of Undo.
- A gap is between the end of a line, an arc or an open polyline that touches nothing and the nearest end or object that
  it would reach by going on. Straight ends go to where they cross. The user sets the widest gap taken for a mistake; it
  starts at a millimetre in the units of the drawing.
- Left alone are open ends of lines side by side, such as walls of two lines, and ends that already pass the other object.
- Only lines and arcs with the same layer, look, group and hyperlink are made into one. The oldest object stays.
- Repairs are worked out on a copy of the objects. Problems that share an object wait for the next pass, which looks at
  what the one before left.

## Consequences

- Ellipses and splines are what ends are brought to, but they are not changed themselves.
- Dimensions that followed an object removed by joining no longer follow anything.
