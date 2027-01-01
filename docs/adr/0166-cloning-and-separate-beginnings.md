# ADR 0166: Cloning, and repositories that began separately

## Status

Accepted. Extends [ADR 0165](0165-getting-commits-from-the-server.md).

## Context

Someone who joins a project has nothing on the computer yet. And a repository made on a server with a README has a first commit of its own, which has
nothing in common with the one made in PongoCAD. Git refuses to merge those unless told to.

## Decision

- "Get a Project from a Server" clones into a folder that does not exist yet, and removes it when that fails or is stopped. Then it shows the drawings and
  scripts of the project to open. It is in the Git menu, in the empty COMMIT panel and on the start page, where there is no such menu.
- The address has to lead to a server over a network, as with adding one. Parts of other repositories (submodules) are not fetched.
- Branches that began separately are merged as if all files were new in both. The window tells that, as a wrong address looks the same.
- New repositories begin with the branch `main`, as on servers, unless the user has set another name for themselves. The installer of git for Windows sets `master` for the
  whole computer, and pushing would then make a second branch beside that of the server.
- The commonest refusals of servers get words on what to do, before what git has said.

## Consequences

- Logging in stays with git: a window of its own on Windows, an SSH key or a credential helper elsewhere.
- The refusals are found by English words in the answers, so another server may not be understood. Its answer is still shown.
