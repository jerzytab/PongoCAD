# Licenses of the parts of PongoCAD

PongoCAD is free software under the **GNU GPL version 3 or later** (the file `LICENSE`).
The program is distributed WITHOUT ANY WARRANTY.

The source code of this version is in the file `PongoCAD-<version>-source.zip`, released together
with the program, and in the repository <https://gitea.jerzytab.pl/jerzytab/PongoCAD>.

| Part | What it is for | License | Text | Source code |
| --- | --- | --- | --- | --- |
| Qt 6 | windows, drawing, PDF and printing; separate libraries `Qt6*.dll` and plugins | LGPL-3.0 | `LGPL-3.0.txt` | <https://download.qt.io/official_releases/qt/> |
| libdxfrw (LibreCAD) | reading and writing DXF, built into the program | GPL-2.0 or later | `GPL-2.0.txt` | in the source code file, `third_party/libdxfrw` |
| libstdc++, libgcc (GCC) | C++ libraries | GPL-3.0 with the exception for GCC libraries | `GCC-RUNTIME-EXCEPTION.txt` | <https://gcc.gnu.org/> |
| winpthreads (MinGW-w64) | threads on Windows | MIT and BSD | `WINPTHREADS.txt` | <https://www.mingw-w64.org/> |

The Qt libraries can be replaced with an own, compatible version: it is enough to replace the DLL files
in the folder of the program. The package for Linux has no Qt nor GCC libraries: it uses those of the system. Qt also contains parts by other authors, listed at
<https://doc.qt.io/qt-6/licenses-used-in-qt.html>.

The icons of the program are its own and have the same license as PongoCAD.
