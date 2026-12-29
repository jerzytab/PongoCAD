# ADR 0119: Groups, aligning objects and writing blocks to files

## Status

Accepted

## Context

Comparing our commands with the list AutoCAD publishes showed three that are
used often and were missing: `GROUP`, `ALIGN` and `WBLOCK`.

## Decision

**Groups.** Every object points to its group (`Entity::group`), and objects of
one group point to the same one. There is no table of groups in the drawing, so
erasing, undo and redo need nothing of their own, and a group ends with its
last object.

- An object is in one group at most. `GROUP` takes it out of the previous one.
- Copies of a whole group (COPY, ARRAY, MIRROR, the clipboard) are a new group
  without a name. Copies of a part of it are in none.
- What a trimmed or broken object leaves behind stays in its group.
- The canvas adds the rest of the group to what was clicked or framed, except
  for objects that cannot be selected, such as those on locked layers.
  `PICKSTYLE` (Ctrl+Shift+A) turns that off until the program is closed.
- Contents of blocks have no groups.

The native format lists groups with the ids of their objects (schema 62,
written only when there are any). In DXF they are `GROUP` objects of the
dictionary `ACAD_GROUP`. AutoCAD allows groups within groups: of those only the
outer one is read.

**ALIGN** takes two pairs of points instead of AutoCAD's three, as the third one
only matters in space. All of it is one step of undo.

**WBLOCK** copies the objects the way the clipboard does, so the file has only
the layers, styles and blocks they use. The base point becomes 0,0. The objects
stay in the drawing. Parameters of a dynamic block are not written, only what
it looks like.

## Consequences

- Names and descriptions of groups are kept from DXF. They can be given and
  changed since [ADR 0124](0124-named-groups.md).
- A copy of a group that has an object on a locked layer is not a group.
