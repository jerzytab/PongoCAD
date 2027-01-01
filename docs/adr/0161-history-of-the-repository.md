# ADR 0161: The history is that of the repository

## Status

Accepted. Changes what HISTORY shows at first; continues [ADR 0143](0143-commit-panel.md) and [ADR 0160](0160-terminal-under-the-scripts.md).

## Context

HISTORY began as a list of versions of one drawing. When it came to scripts too, the same repository had one history beside the
drawing and another, often empty, beside the script. It looked as if there were two repositories, while COMMIT showed one.

## Decision

- HISTORY lists all commits of the current branch. It is the same list beside every file of the repository, and the choice in it stays when
  the user goes to another tab.
- A commit shows its files, grouped as in COMMIT, and a file its changes: objects of a drawing or lines of a text. Of a merge we show what it
  brought to the branch.
- "Only this file" gives back the versions of one file. Those saved without git belong to a drawing and not to the repository, so they are
  only there. Outside a repository there is nothing else to show.
- The panels COMMIT and HISTORY stay open or closed when the user goes from a drawing to a script and back.

## Consequences

- To see a change in a drawing that is not open, the drawing is opened. Of one that has been deleted since, only the list of changes is shown.
- Branches are not drawn, and at most 500 commits are listed.
