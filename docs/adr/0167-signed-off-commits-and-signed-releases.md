# ADR 0167: Signed-off commits and signed releases

## Status

Accepted

## Context

The [OpenSSF Baseline](https://baseline.openssf.org) asks that authors say they may share their work, that releases can be checked, and that
only tested commits reach the main branch. The primary repository is on Gitea, and the tests run on GitHub (ADR 0134).

## Decision

- **Commits are signed off** with the line of the Developer Certificate of Origin. There is no agreement to sign, so a contributor keeps the
  copyright. A job on GitHub checks the commits made since this decision, without those that only merge.
- **COMMIT has a switch for that line**, remembered in the settings of the repository (`pongocad.signoff`), since projects differ. It is off at first:
  most people keep drawings for themselves.
- **One list of sums is signed** with a key of GnuPG, and not each file. The key is on the computer of the maintainer, not at GitHub, so taking
  over an account is not enough to make a false release.
- **The maintainer asks GitHub for the results before merging to `main`**, with `release.cmd tests`. Gitea could wait for them by itself only if GitHub had a
  token that can write to the primary repository, which is a greater danger than what it would help with.

## Consequences

- Merging an untested commit is still possible by hand. What stops it is the habit and the list in RELEASING.
- Windows still warns about an unknown publisher: that needs a paid certificate.
