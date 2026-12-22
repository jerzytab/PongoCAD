# Licencje składników MicroCAD-a

MicroCAD jest wolnym oprogramowaniem na licencji **GNU GPL w wersji 3 lub nowszej**
(plik `LICENSE`). Program jest rozpowszechniany BEZ ŻADNEJ GWARANCJI.

Kod źródłowy tej wersji jest w pliku `MicroCAD-<wersja>-source.zip`, wydawanym razem
z programem, oraz w repozytorium <https://gitea.jerzytab.pl/jerzytab/MicroCAD>.

| Składnik | Do czego służy | Licencja | Tekst | Kod źródłowy |
| --- | --- | --- | --- | --- |
| Qt 6 | okna, rysowanie, PDF i druk; osobne biblioteki `Qt6*.dll` i wtyczki | LGPL-3.0 | `LGPL-3.0.txt` | <https://download.qt.io/official_releases/qt/> |
| libdxfrw (LibreCAD) | odczyt i zapis DXF, wbudowana w program | GPL-2.0 lub nowsza | `GPL-2.0.txt` | w pliku z kodem źródłowym, `third_party/libdxfrw` |
| libstdc++, libgcc (GCC) | biblioteki C++ | GPL-3.0 z wyjątkiem dla bibliotek GCC | `GCC-RUNTIME-EXCEPTION.txt` | <https://gcc.gnu.org/> |
| winpthreads (MinGW-w64) | wątki w Windows | MIT i BSD | `WINPTHREADS.txt` | <https://www.mingw-w64.org/> |

Biblioteki Qt można podmienić na własną, zgodną wersję: wystarczy zastąpić pliki DLL
w folderze programu. Qt zawiera też składniki innych autorów, wymienione na stronie
<https://doc.qt.io/qt-6/licenses-used-in-qt.html>.

Ikony programu są własne i mają tę samą licencję co MicroCAD.
