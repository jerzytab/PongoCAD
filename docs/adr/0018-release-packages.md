# ADR 0018: Packages of the program

## Status
Accepted. Version 0.1.0; the installer and release 1.0 are postponed until the missing features are added.

## Context
The program should work on a computer without Qt and a compiler. libdxfrw (GPL) and Qt (LGPL)
require including the texts of the licenses and making the source code available.

## Decision
1. **CPack** with the `package` preset (Release, without tests) makes a ZIP archive.
2. **Everything lies next to `MicroCAD.exe`**, so there is one obvious file to run, and Qt
   plugins are found without `qt.conf`. The GCC libraries are taken from the compiler that
   builds the program, not from Qt, which was built with an older version.
3. **A separate source package** also contains libdxfrw in `third_party/`, which CMake uses when
   the folder exists. So it builds without downloading (the tests download Catch2).
4. **The texts of licenses** are in `LICENSE` and `licenses/`, and the "About" window (`ABOUT`)
   gives the version, the license and the lack of warranty.
5. The version number has one source: `project(VERSION)` in the main `CMakeLists.txt`.

## Consequences
- The files are not digitally signed, so Windows SmartScreen may warn at the first run.
- Packages are made only for Windows (64 bit). Linux and macOS are not prepared.
- When publishing a package, one must provide the source package of the same version next to it.
