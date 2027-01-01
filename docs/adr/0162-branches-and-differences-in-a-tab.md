# ADR 0162: Branches, rolling back and differences in a tab

## Status

Accepted. Extends [ADR 0143](0143-commit-panel.md); branches are no longer left to other programs.

## Context

COMMIT could commit and send, but not go to another branch or drop a change. The differences of a file had only the narrow
panel, and "Add Server" stood among the buttons of each commit, though it is needed once.

## Decision

- Above the list there are buttons to look for changes again, roll back, show the differences and push, and the branch with a menu of the
  others. Below the description there are only Commit and Commit and Push.
- Without a server, pushing asks for its address and goes on. With Commit and Push it is asked before the commit.
- Switching uses `git switch`, which refuses when uncommitted changes would be lost. We never force nor stash; the message names the files.
  Unsaved files of the repository are saved first, with consent.
- Rolling back asks which files. New files are not in the last commit, so they are left alone.
- After either, open drawings and scripts whose files have changed are read again. A file that the branch does not have stays open.
  One with unsaved changes is not replaced, unless the user has chosen to roll it back.
- Programs of the repository run only with consent, as with a commit. When it has filters of its own there is no way without them: the files
  would be written other than they are meant to be.
- The differences of a file open in one tab, used again for the next file. Texts stand side by side with empty rows where the other side
  has more. Drawings are two views that move together, without the tools of the canvas.

## Consequences

- There is no merging, rebasing, deleting of branches nor getting commits from the server. Branches of the server are those known since the last
  fetch in another program.
- Undo of a drawing begins anew after it is read again. In scripts it goes on.
