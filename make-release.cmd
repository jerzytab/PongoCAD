@echo off
rem Makes everything that is given to users, in build\package\packages:
rem   PongoCAD-<version>-win64.exe   the installer (when Inno Setup 6 is there)
rem   PongoCAD-<version>-win64.zip   the program to unpack and run
rem   PongoCAD-<version>-source.zip  the source code, which the GPL requires
rem Double-click it or run it in a terminal. Other folders can be given before:
rem   set QT_DIR=D:\Qt\6.12.0\mingw_64
rem   set TOOLS_DIR=D:\CLion\bin

setlocal
cd /d "%~dp0"

rem The newest ones; the last found stays.
if not defined QT_DIR for /d %%D in ("C:\Qt\6.*") do if exist "%%~D\mingw_64\bin\windeployqt.exe" set "QT_DIR=%%~D\mingw_64"
if not defined TOOLS_DIR for /d %%D in ("%ProgramFiles%\JetBrains\CLion*" "%LOCALAPPDATA%\Programs\CLion*") do if exist "%%~D\bin\mingw\bin\g++.exe" set "TOOLS_DIR=%%~D\bin"
if not defined QT_DIR echo Qt 6 for MinGW was not found in C:\Qt. Set QT_DIR.& goto failed
if not defined TOOLS_DIR echo CLion was not found. Set TOOLS_DIR to its bin folder.& goto failed

set "PATH=%TOOLS_DIR%\mingw\bin;%TOOLS_DIR%\ninja\win\x64;%TOOLS_DIR%\cmake\win\x64\bin;%QT_DIR%\bin;%PATH%"
echo Qt:    %QT_DIR%
echo Tools: %TOOLS_DIR%

echo.
echo === Building ===
cmake --preset package "-DCMAKE_PREFIX_PATH=%QT_DIR:\=/%" || goto failed
rem Four at a time: more would need a lot of memory.
cmake --build --preset package --parallel 4 || goto failed

echo.
echo === Packing ===
cpack --preset package || goto failed
cpack --preset package-source || goto failed

set "INNO="
for %%D in ("%ProgramFiles(x86)%\Inno Setup 6" "%ProgramFiles%\Inno Setup 6" "%LOCALAPPDATA%\Programs\Inno Setup 6") do if exist "%%~D\ISCC.exe" set "INNO=%%~D"
if not defined INNO (
    echo.
    echo There is no installer, because Inno Setup 6 was not found: https://jrsoftware.org/isdl.php
    goto done
)
set "PATH=%INNO%;%PATH%"
cpack --preset installer || goto failed

:done
echo.
echo === Ready: %CD%\build\package\packages ===
dir /b build\package\packages\PongoCAD-*
if not defined NO_PAUSE pause
exit /b 0

:failed
echo.
echo === It did not work. The reason is above. ===
if not defined NO_PAUSE pause
exit /b 1
