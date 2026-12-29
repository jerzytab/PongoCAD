# ADR 0096: Purging unused table items

## Status

Accepted

## Context

Blocks, layers, styles and linetypes stay in the drawing after the last object that used them is gone. Linetypes could
not go at all, because their ids were places in the table.

## Decision

- `unusedItems()` finds everything that can go at once, also what only other unused things use. `removableItems()` does
  the same for a choice: what something outside the choice uses stays.
- Linetype ids are no longer places in the table. The table is sorted by ids, purging leaves holes, and a new linetype
  gets the number after the last one. So objects need no renumbering, in blocks and in the undo history either.
- These always stay: layer 0, the current layer and styles, "Standard" of texts and tables, linetypes that every new
  drawing has, layers of underlays and underlays themselves (see `EXTERNALREFERENCES`), linetypes named in saved layer
  states.
- A saved layer state does not keep its layers: restoring one already passes over layers that are gone.
- It is one step for undo.

## Consequences

- Objects of zero length and empty texts are not purged; `AUDIT` finds them ([ADR 0099](0099-file-menu.md)).
