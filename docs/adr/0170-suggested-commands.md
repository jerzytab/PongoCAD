# ADR 0170: Commands suggested beside the selected objects

## Status

Accepted.

## Context

The commands most often wanted depend on what is selected: a hatch is edited, lines are joined, a block is opened. They are in different menus and have to be known.

## Decision

1. **A bar with at most seven buttons above the selected objects.** First the commands made for such objects, then Move, Copy, Rotate, Mirror and Erase. Only commands that take the
   selection as it is are there, as one that asks for objects again would be no help.
2. **Fixed rules** (`tools::suggestedCommands`), the same for everybody. A bar that learned from the user would move its buttons about, and the hand could not learn them.
3. **Out of the way.** The bar leaves room for grips, goes below the objects when there is no room above, and is gone as soon as a command, a grip or a text is begun. It never takes
   the keyboard. Objects on locked layers get none.
4. **On from the start**, as those who need it would not look for it in the settings. The right button on the bar switches it off.

## Consequences

- The bar and the quick properties stand at different sides of the objects, so both can be used.
