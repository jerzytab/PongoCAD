# ADR 0128: Installer

## Status

Accepted

## Context

A ZIP archive ([ADR 0018](0018-release-packages.md)) has to be unpacked by hand, makes no shortcut and does not open
drawings with a double click. Making it took several commands with the right folders in `PATH`.

## Decision

- **Inno Setup 6 through CPack.** The installer has the same files as the ZIP, from the same `install()` rules. Inno Setup
  is free, has Polish texts and makes one `.exe`. NSIS would need more own scripts, and WiX is meant for companies.
- **For one user by default**, in `%LOCALAPPDATA%\Programs`, without the password of an administrator. The first window lets
  the user install for everybody instead.
- **`.mcad` files open in MicroCAD.** `.dxf` files stay with the program that has them; MicroCAD only appears under Open with.
- **Uninstalling leaves** drawings, settings, chats and packages of the user.
- **One file makes a release**, `make-release.cmd`. It finds Qt and the tools of CLion by itself. A PowerShell script would not
  run on many computers without changing their settings.
- `AppId` never changes, so that a newer version replaces the installed one.

## Consequences

- Inno Setup has to be installed to make the installer. Without it the ZIP archives are still made.
- The installer is not signed; Windows SmartScreen may warn. A certificate costs money every year.
- There is nothing for Linux yet.
