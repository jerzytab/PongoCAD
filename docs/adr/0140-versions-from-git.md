# ADR 0140: Versions of a drawing from git

## Status

Accepted

## Context

Some keep their drawings in a git repository. The older versions are there, but to compare one with the drawing
([ADR 0139](0139-comparing-drawings.md)) it had to be taken out by hand first.

## Decision

- When the open drawing lies in a repository, `COMPARE` first lists the commits that changed it: date, author and
  description. Files can still be chosen. Without git, or for a drawing git does not follow, it asks for a file at once.
- The program calls the installed `git` instead of bringing a library: it knows every kind of repository, and those who
  have repositories have it. Packages do not require it.
- The repository is only read, with `git log` and `git cat-file`. It may come from anybody, so pagers, signature
  programs, converters and file watchers named in its settings are not run, and nothing is downloaded.
- A version is read through a temporary file, but what it points at is looked for beside the drawing.

## Consequences

- At most the last 500 versions of the current branch are listed. Changes made only while merging are left out.
- Attached drawings are compared as they are now, not as they were then.
- Versions kept in Git LFS cannot be read.
