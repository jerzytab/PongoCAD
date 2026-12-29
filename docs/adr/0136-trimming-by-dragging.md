# ADR 0136: Trimming by dragging

## Status

Accepted

## Context

Cleaning a drawing with TRIM needed a click for every part. The option Crossing takes many objects, but only in
a rectangle, and it must be asked for each time.

## Decision

- While TRIM and EXTEND ask for a part, dragging with the button held draws a path. All that it crosses is trimmed or
  extended when the button is let go, as one step of Undo. In TRIM the parts fade while the path is drawn.
- A tool says with `takesStrokes()` whether it wants paths now. Only then a click waits for the button to be let go,
  because before that it cannot be told from the beginning of a path. Esc drops the path and leaves the command on.
- Objects are cut by the edges as they were before the path, so its direction does not matter.
- EXTEND moves one end of each object. The path is shown without the result: looking for boundaries in the whole drawing
  at each move would be slow in large ones.

## Consequences

- Other commands that take one object after another can use paths too.
