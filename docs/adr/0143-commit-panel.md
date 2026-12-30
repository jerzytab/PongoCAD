# ADR 0143: Commits from the program

## Status

Accepted

## Context

With the history of a drawing in the program ([ADR 0142](0142-history-panel.md)), leaving it only to make a commit is a
nuisance. Programs for git also cannot tell what has changed in a drawing.

## Decision

- `COMMIT` is a panel at the side with the files that have changed in the repository of the drawing, what has changed in the
  chosen one since the last commit, a description and a button. A dot on its icon tells that some drawing has changed.
- A change chosen in the list, here and in `HISTORY`, is seen in the colours of `COMPARE` over the paler drawing, without its
  window. Both versions come from the list, so it works for old commits too. It ends with Esc, a click in the drawing or
  the next change of it, as it is not a mode to work in. Double-clicking a file does nothing: it was too easy to do while
  ticking. Tools → Git has the comparing with the last commit, and what can be done with the repository.
- Nothing goes with a commit by accident. Changed drawings are ticked at first, new ones only when they are on the screen;
  deleted and other files never. The commit has only the ticked files, whatever another program has put in the index.
- Drawings with unsaved changes count as changed and are saved before the commit.
- A repository can come from anybody, and a commit runs its hooks and filters. Filters run even for the list of changes. So
  what the repository itself names is switched off, until the user lets it run in that repository, once for all. Settings
  of the user for the whole computer, such as those of Git LFS, work all the time.
- Git runs in the background, one thing at a time.
- Commits can be sent to the server of the repository, only the current branch and never over the commits of others. When
  the server has more, the user is sent to a program for git: getting them may need merging.
- Git asks for passwords and keeps them; the program does not see them. An address with a password in it is refused.
- For sending there is no way without what the repository names, as Git LFS sends drawings by a hook. So the user allows it
  or nothing is sent. This includes an address on this computer, since the repository there has hooks of its own.
- No getting, branches, merging or changing of the last commit.

## Consequences

- With the filters of an unknown repository off, a file may be listed as changed though it is not.
- In a very large repository the list takes a while after each saving, but nothing waits for it.
- The name and address of the author are asked for when git does not know them, and kept only for that repository.
