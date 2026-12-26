# ADR 0133: AppImage

## Status

Accepted. Extends [ADR 0129](0129-linux-package.md).

## Context

A package fits one system, and some have no Qt that is new enough, such as Ubuntu 24.04. An AppImage is one file that runs on
many systems without installing.

## Decision

- **It is made on Debian 13**, like the `.deb`, because the file runs only on systems with the same or newer basic libraries:
  glibc 2.39 (Ubuntu 24.04, Fedora 40) or newer.
- **Qt and what it needs are inside**, so the file has about 45 MB. Drivers, fonts and other things tied to a computer come from
  the system.
- **It is packed by `linuxdeploy`**, the usual tool. Each tool has a fixed version and a checksum in the `Dockerfile`, because they
  come from GitHub and not from Debian.
- **The parts for Wayland and `libOpenGL` are added by us**: the tool leaves them out.
- **The packages of the systems stay.** They are smaller, get repairs of Qt from the system and add PongoCAD to the menu.

## Consequences

- An error in Qt or OpenSSL is repaired only by a new AppImage.
- The file is not added to the menu nor connected with `.pongo` files. Programs such as AppImageLauncher can do it.
- The licenses of the libraries inside are in `usr/share/doc` of the AppImage.
