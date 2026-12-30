# ADR 0142: A panel for the history of a drawing

## Status

Accepted

## Context

`COMPARE` began with a window that listed the versions from git ([ADR 0140](0140-versions-from-git.md)) and from the history
of the drawing ([ADR 0141](0141-history-of-a-drawing.md)). It had to be opened for each look, and did not tell what a version
had changed.

## Decision

- `HISTORY` is a panel, like the log of git in the programs of JetBrains, but of one drawing and not of a project: no
  branches, merging or pushing. It is below the drawing at first and can stand at a side too.
- The list has both kinds of versions together, by date. The details tell what the chosen version changed since the one
  before it, or how two chosen ones differ.
- A chosen change is shown on the canvas ([ADR 0143](0143-commit-panel.md)); comparing whole drawings there stays with the
  window of `COMPARE`. It works on the open drawing, so of two old versions the newer
  one is opened as a copy first. A copy has no file: saving cannot put an old version in the place of the drawing.
- Versions are read in the background by one thread, and only when the panel is seen. The list is read again when the
  drawing is saved and when the user comes back to the program, as another one may have made a commit.
- `COMPARE` now asks only for a file. The window with versions is gone.

## Consequences

- The details need two versions to be read whole. In large drawings they come after a while, but nothing waits for them.
- Hatch patterns are common to the whole program, so before they change the reading has to end.
- The default places of panels changed, so an arrangement saved by an older program is given up once.
