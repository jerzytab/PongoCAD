# Parts that PongoCAD uses

What they are for and under which licenses is listed in [licenses](../licenses/README.md).

## How they are chosen

A new part is added only when writing it ourselves would be worse. It has to:

- have a license that goes with GPL-3.0-or-later,
- be open source and looked after, with a way to report security problems,
- work on Windows and Linux,
- be worth its size. The reasons are written down in [docs/adr](adr).

## Where they come from

| Part | Where the version is set | How it is checked |
| --- | --- | --- |
| LibreDWG | [src/io/dwg/CMakeLists.txt](../src/io/dwg/CMakeLists.txt) | SHA-256 |
| PROJ, SQLite | [src/geodesy/Proj.cmake](../src/geodesy/Proj.cmake) | SHA-256 |
| libdxfrw | [src/io/dxf/CMakeLists.txt](../src/io/dxf/CMakeLists.txt) | commit of Git |
| Catch2, only for the tests | [CMakeLists.txt](../CMakeLists.txt) | commit of Git |
| Qt and the compiler on Windows | installed by the person who builds: the installer of Qt, CLion | by their installers |
| Qt and the compiler on Linux | [packaging/linux](../packaging/linux), lists for each system | by the package manager |
| Tools of the AppImage | [appimage.Dockerfile](../packaging/linux/appimage.Dockerfile) | SHA-256 |
| Actions of GitHub | [.github/workflows](../.github/workflows) | commit of Git |

CMake downloads the first four by itself. The source package of a release carries those that are built into the program.

## How they are kept up to date

There is no program that proposes updates ([ADR 0134](adr/0134-checks-on-github.md)). The maintainer looks at the security pages below
**before every release** and when news of a problem comes:

- [LibreDWG](https://github.com/LibreDWG/libredwg/security/advisories)
- [libdxfrw](https://nvd.nist.gov/vuln/search#/nvd/home?keyword=libdxfrw&resultType=records)
- [PROJ](https://github.com/OSGeo/PROJ/security/advisories)
- [SQLite](https://www.sqlite.org/cves.html)
- [Qt](https://wiki.qt.io/List_of_known_vulnerabilities_in_Qt_products)

A problem of medium or higher severity that PongoCAD can meet is repaired before the release, by a newer version or by avoiding it
on our side. One that it cannot meet, because that code is not used, does not stop the release, and the reason is written in its notes.
A part whose license changes to one that does not go with the GPL is not updated, and is replaced.
