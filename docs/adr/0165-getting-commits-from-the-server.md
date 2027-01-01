# ADR 0165: Getting commits from the server

## Status

Accepted. Uses the merging of [ADR 0164](0164-merging-branches-in-a-tab.md).

## Context

When somebody else has pushed first, git refuses a push. Until now the user had to go to another program then.

## Decision

- "Get and Merge" fetches, and then merges the branch of the server as any other one: with the same preview, questions and tab. When a push is refused
  because of newer commits, the program offers the same.
- The program talks to the server only when the user asks for it. Looking there by itself could open windows for passwords, and would tell the server
  when somebody works. The number of new commits is therefore as of the last time.
- Fetching writes only what is known of the branches of the server. It uses its own list of what goes where, as the one in the settings of a repository
  could write over the branches here.
- After merging, pushing is another step, so that the result can be seen first, and withdrawn.
- Programs that the repository names for the server need consent, as with pushing.

## Consequences

- When the branch had nothing of its own, it only moves on to the commits of the server, and there is nothing to withdraw.
- Branches deleted on the server stay listed here.
- A repository without any commit cannot get those of a server; cloning serves for that ([ADR 0166](0166-cloning-and-separate-beginnings.md)).
