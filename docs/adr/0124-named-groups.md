# ADR 0124: Named groups

## Status

Accepted

## Context

Groups ([ADR 0119](0119-groups.md)) could carry a name and a description, but only when they came from a DXF file.

## Decision

- `GROUP` started with nothing selected asks for the objects itself and offers Name (N) and Description (D) meanwhile.
  With objects already selected it joins them at once, without a name, as before.
- `CLASSICGROUP` opens the list of the groups of the current space. Names, descriptions and groups taken apart are put
  in the drawing when the window closes, as one step of undo.
- Names follow the rules of names in DXF tables: without `< > / \ " : ; ? * | , = ` and the backquote, and unique
  whatever the case of letters. Any number of groups may have no name.
- While a command waits for objects, `G` opens the same list to choose a group from. It adds to what is selected.
  A list was chosen over typing the name, because there a group without a name can be chosen too.
- A tool says with `Tool::choosesWhileSelecting()` that its options may be typed while objects are being selected.

## Consequences

- Objects that cannot be selected, such as those on locked layers, are left out when a group is selected, as with a click.
- While a command waits for objects, `G` no longer starts `GROUP`.
