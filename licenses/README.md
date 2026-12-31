# Licenses of the parts of PongoCAD

PongoCAD is free software under the **GNU GPL version 3 or later** (the file `LICENSE`).
The program is distributed WITHOUT ANY WARRANTY.

The source code of this version is in the file `PongoCAD-<version>-source.zip`, released together
with the program, and in the repository <https://github.com/jerzytab/PongoCAD>.

| Part | What it is for | License | Text | Source code |
| --- | --- | --- | --- | --- |
| Qt 6 | windows, drawing, PDF and printing; separate libraries `Qt6*.dll` and plugins | LGPL-3.0 | `LGPL-3.0.txt` | <https://download.qt.io/official_releases/qt/> |
| Qt PDF with PDFium | reading PDF files; `Qt6Pdf.dll` | LGPL-3.0; PDFium and its parts: BSD and other free licenses | `LGPL-3.0.txt`, <https://doc.qt.io/qt-6/qtpdf-licensing.html> | <https://download.qt.io/official_releases/qt/> |
| libdxfrw (LibreCAD) | reading and writing DXF, built into the program | GPL-2.0 or later | `GPL-2.0.txt` | in the source code file, `third_party/libdxfrw` |
| LibreDWG | reading and writing DWG files; a separate program, `pongocad-dwg` | GPL-3.0 or later | `LICENSE` | in the source code file, `third_party/libredwg` |
| PROJ | coordinate systems of maps, built into the program; it contains the EPSG Geodetic Parameter Dataset of IOGP, <https://epsg.org> | MIT; the terms of use of EPSG | `PROJ.txt`, <https://epsg.org/terms-of-use.html> | in the source code file, `third_party/proj` |
| SQLite | reading the list of coordinate systems, built into the program | public domain | <https://www.sqlite.org/copyright.html> | in the source code file, `third_party/sqlite` |
| libstdc++, libgcc (GCC) | C++ libraries | GPL-3.0 with the exception for GCC libraries | `GCC-RUNTIME-EXCEPTION.txt` | <https://gcc.gnu.org/> |
| winpthreads (MinGW-w64) | threads on Windows | MIT and BSD | `WINPTHREADS.txt` | <https://www.mingw-w64.org/> |

The Qt libraries can be replaced with an own, compatible version: it is enough to replace the DLL files
in the folder of the program. The packages for Linux have no Qt nor GCC libraries: they use those of the system.
The AppImage contains Qt and other libraries of Debian 13; their licenses are in its folder `usr/share/doc`, their source code at
<https://sources.debian.org/>, and `PongoCAD-<version>-x86_64.AppImage --appimage-extract` unpacks it to replace them. Qt also contains parts by other authors, listed at
<https://doc.qt.io/qt-6/licenses-used-in-qt.html>.

The icons of the program are its own and have the same license as PongoCAD.
