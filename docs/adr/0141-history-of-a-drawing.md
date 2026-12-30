# ADR 0141: The history of a drawing

## Status

Accepted

## Context

Most users have no git repository ([ADR 0140](0140-versions-from-git.md)). They keep copies such as `plan2_final.pongo`,
and later do not know what is in which.

## Decision

- `SAVEVERSION` keeps the drawing as it is now, with a description. Nothing is kept without asking, so the file does not
  grow by itself.
- All versions are in one file beside the drawing, `plan.pongohistory`. The drawing does not grow and can be sent without
  its past. For a DXF drawing it is `plan.dxf.pongohistory`, as `plan.pongo` beside it may be another drawing.
- The file is CBOR: a list of dates, descriptions and whole `.pongo` files. A version of a DXF drawing thus keeps more than
  the DXF does. The file is replaced only when the new one has been written whole, and one that cannot be read is never
  written over.
- They are listed together with those from git ([ADR 0142](0142-history-panel.md)). They can be deleted there, after a question.

## Consequences

- Versions are whole, not differences: simple and safe, but a hundred versions take the room of a hundred drawings.
- Who moves or renames the drawing has to do the same with its history. `SAVEAS` starts a new one.
- Images and attached drawings are only pointed at, as in the drawing itself.
