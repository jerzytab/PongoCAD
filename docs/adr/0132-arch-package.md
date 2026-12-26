# ADR 0132: Package for Arch Linux

## Status

Accepted. Extends [ADR 0129](0129-linux-package.md) and [ADR 0131](0131-debian-package.md).

## Context

A package was wanted for Arch Linux too. CPack cannot make one.

## Decision

- **A `PKGBUILD` in `packaging/linux`**, the usual recipe of Arch. `make-release-linux.sh` builds and installs PongoCAD into
  a folder, and `makepkg` only packs it, so all systems share the same rules.
- **`makepkg` works as an ordinary user** in the container, because it refuses to work as root.

## Consequences

- Arch has no releases: its libraries change all the time. The package fits the Arch of the day it was made and may need to be
  made again after a big update of Qt.
- It is not in the AUR. That needs a recipe that downloads the source code of a published release.
