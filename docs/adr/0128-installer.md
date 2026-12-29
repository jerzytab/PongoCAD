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
- **`.pongo` files open in PongoCAD.** `.dxf` files stay with the program that has them; PongoCAD only appears under Open with.
- **The languages are chosen on a page of the installer**: any number of them, at first the one of the installer. A new
  language needs one line in `cmake/InstallerLanguages.pas` and one in `ProgramSettings.cpp`, besides its dictionary. The choice is in `languages.ini` beside the program, which then offers only these languages in the settings. A later installer
  suggests the same choice. Without the file, as in the ZIP, all are there.
- **The dictionary stays in the program** whatever is chosen. It takes about 0.5 MB of 58, English is the language of the
  code, and Polish texts are needed to read drawings made in Polish ([ADR 0067](0067-language.md)).
- **Data for debuggers is removed** from the program and the libraries of the compiler: 58 MB installed in place of 87.
- **Uninstalling leaves** drawings, settings, chats and packages of the user.
- **One file makes a release**, `make-release.cmd`. It finds Qt and the tools of CLion by itself. A PowerShell script would not
  run on many computers without changing their settings.
- `AppId` never changes, so that a newer version replaces the installed one.

## Consequences

- Inno Setup has to be installed to make the installer. Without it the ZIP archives are still made.
- The installer is not signed; Windows SmartScreen may warn. A certificate costs money every year.
- Linux has a package of its own ([ADR 0129](0129-linux-package.md)).
