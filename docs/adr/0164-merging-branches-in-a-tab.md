# ADR 0164: Merging branches in a tab

## Status

Accepted. Uses the merging of files of [ADR 0163](0163-merging-drawings-and-scripts.md); extends [ADR 0162](0162-branches-and-differences-in-a-tab.md).

## Context

Merging has to be possible for someone who does not know git. Git itself merges drawings as lines of text and leaves marks of conflicts in the
files, so a drawing with a conflict does not open at all.

## Decision

- "Merge Changes" asks only for the other branch, and says at once how many commits and files would come and how many questions there are. A merge
  that would write over changes that are not committed cannot be begun.
- Git compares the trees and keeps the result, and we merge the files. The result becomes a commit beside the branch, made with an index of its own,
  and at the end the branch moves on to it with `git merge --ff-only`. Git checks all the files then before it writes any. Until that moment nothing in the
  folder has changed, so giving up needs no cleaning.
- When there are questions, a tab shows my version, the result and the other one, for each question. Finishing is possible once all have an answer.
  The answers are kept in the program only.
- Lines are merged in scripts and in a few kinds of plain text. Of other files one version is chosen, with its date and author to help.
- A branch without commits of its own only moves on, as in git. Merging to and fro then ends with the same commit on both.
- After merging, the tab lists what has come, with the differences of each file. The program cannot know whether it makes sense together.
- A merge can be withdrawn while it is the last thing done on the branch and the server does not have it. It is found in the log that git keeps of the branch,
  so this works after the program is closed too. `git reset --keep` does it, which refuses when changes would be lost.
- Hooks and filters of the repository need consent, as with switching a branch.

## Consequences

- A file with a new name counts as deleted under the old one. When the other branch has changed it, there is a question and both files may have to be looked at.
- Commits of merges are not signed, and hooks for commits do not run with them.
- In texts the columns of both versions show what did not clash already merged. Only the coloured lines are different.
- A merge begun in another program still has to be finished there.
- Branches of a server are those known since the last fetch.
