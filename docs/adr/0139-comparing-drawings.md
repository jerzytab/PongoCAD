# ADR 0139: Comparing drawings

## Status

Accepted

## Context

A drawing comes back from somebody else, or one wants to know what has changed since last week. Versions from git and a
history of the drawing are to come later and need the same: two drawings and what differs between them.

## Decision

- `COMPARE` compares the open drawing with a file, `.pongo` or `.dxf`. The other drawing is first told in the layers,
  linetypes, layouts and units of this one, matched by names as in pasting. After that objects can be compared directly.
- Objects are paired by the same shape in the same place, then by the same number, then by points they have in common.
  Numbers alone are not enough: two copies of a drawing give the same number to different new objects, and DXF has none.
- Shapes are compared as lists of numbers and words, with a tolerance for what files round off. What fields write, the
  scale an annotative object is shown at and the folder of an image are no differences.
- A window lists what was added, changed and removed. On the canvas the drawing gets paler and the differences are green,
  orange and red. Which file is newer is guessed by the time it was saved, and the user can turn that round.
- Any of the differences can be taken over in one step of Undo. Objects on locked layers are left alone.

## Consequences

- Layers and blocks of one name keep the properties and contents of this drawing. That they differ is only said.
- Layouts that only one drawing has are named, not compared.
- An object moved in a file without numbers may be shown as removed and added.
- Constraints are not compared, and new objects do not bring their groups.
