# ADR 0131: Package for Debian and Ubuntu

## Status

Accepted. Extends [ADR 0129](0129-linux-package.md).

## Context

After the package for Fedora, one was wanted for Debian and Ubuntu, which most people with Linux use.

## Decision

- **One `.deb` for both**, made by CPack on Debian 13 from the same `install()` rules. Of the systems it is meant for, Debian 13
  has the oldest libraries, and a program made with older ones runs with newer ones.
- **It takes Qt from the system**, as on Fedora. PongoCAD needs Qt 6.8, so Ubuntu 24.04 with its Qt 6.4 is left out.
- **One script for all systems**: `make-release-linux.sh` makes the package of the system it runs on, `make-release-linux.cmd`
  runs it on Windows in a container for each of them.
- **The oldest supported compiler is GCC 14**, the one of Debian 13. It lacks `std::from_range` and `append_range`.
- **A loop never goes over a part of a temporary object** (`for (x : pieces().lines)`). Compilers older than GCC 15 destroy the
  object before the first turn, and the loop reads freed memory. The object gets a name in the loop:
  `for (const auto made = pieces(); const auto& x : made.lines)`.

## Consequences

- The package is checked by installing it on clean Debian 13 and Ubuntu 26.04.
- It has no e-mail address of a maintainer, which Debian asks for, until the project has its own.
- It is not in the repositories of these systems, so a new version has to be downloaded by hand.
