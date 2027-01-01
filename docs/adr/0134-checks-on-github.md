# ADR 0134: Automatic checks on GitHub

## Status

Accepted

## Context

Work goes on on Gitea, which has no runner, so the tests never ran by themselves. There is a public copy of the repository
on GitHub, and [OpenSSF Scorecard](https://scorecard.dev) rates projects there.

## Decision

- **The checks run in the copy on GitHub**: the tests on Linux and Windows, the sanitizers, CodeQL and Scorecard.
- **Linux is tested on Debian 13**, on which the packages are made (ADR 0131). macOS is left out: PongoCAD is not made for it.
- **Tests run one after another**, because they share temporary files and settings.
- **What is downloaded has a checksum**, and the jobs may only read the code. Arch Linux is the exception: it has no releases.
- **No Dependabot**: the copy is overwritten from Gitea, together with what it would propose.

## Consequences

- A result comes only after a push to `main` or `development`.
- Actions, images and Catch2 have to be updated by hand.
