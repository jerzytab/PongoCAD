# ADR 0129: Package for Fedora

## Status

Accepted

## Context

PongoCAD had never been built outside Windows. There is a computer with Fedora to try it on, and a free program for
everybody ([digital public good](../DIGITAL_PUBLIC_GOOD.md)) should not need a paid system.

## Decision

- **An RPM made by CPack**, from the same `install()` rules file. On Linux they put the program, its icons, the entry of
  the menu and the type of `.pongo` files where the system looks for them.
- **Qt comes from the system**, not from the package: 6 MB instead of about 60, and Fedora repairs the libraries. So a
  package fits one release of Fedora. An AppImage or Flatpak for all systems may come later.
- **It is built in a container** with `make-release-fedora.cmd`, so that it can be made on Windows, or on Fedora itself with
  `make-release-fedora.sh`. Both do the same. The source is read-only in the container.
- **Warnings are not errors in this build**: the compiler of Fedora is newer than ours and finds new ones.
- **The frame of the window is the one of the desktop.** Only on Windows does PongoCAD draw it itself.
- **On a screen smaller than its usual size the first window is maximized.** Otherwise the console was below the edge.
- **Paths written on Windows** (`\\server\a`, `C:\a\b.shx`) are understood on Linux too, because drawings come from there.

## Consequences

- API keys for the chat are kept only until PongoCAD is closed; the store of keys of Linux is not used yet.
- Fonts are not packed with a drawing, and AutoCAD's fonts such as Arial are replaced when the system has none.
- The languages are not chosen while installing: all of them are there.
- The package is not signed. `dnf` installs a local file anyway and says so.
