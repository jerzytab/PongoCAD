@echo off
rem Makes the packages for Linux on Windows, in containers of Docker Desktop, in build\linux:
rem   pongocad-<version>-1.fc<release>.x86_64.rpm   Fedora
rem   pongocad_<version>_amd64.deb                  Debian and Ubuntu
rem   pongocad-<version>-1-x86_64.pkg.tar.zst      Arch Linux
rem   PongoCAD-<version>-x86_64.AppImage           one file for many systems, without installing
rem One of them:      make-release-linux.cmd debian
rem Before a release: set FRESH=1, to download the repaired libraries of these systems

setlocal
cd /d "%~dp0"
docker info >nul 2>nul || (echo Start Docker Desktop first.& goto failed)
if not exist build\linux mkdir build\linux
if "%~1"=="" (
    call :package fedora 45 || goto failed
    call :package debian 13 || goto failed
    call :package arch latest || goto failed
    call :package appimage 13 || goto failed
) else (
    if "%~1"=="fedora" call :package fedora 45 || goto failed
    if "%~1"=="debian" call :package debian 13 || goto failed
    if "%~1"=="arch" call :package arch latest || goto failed
    if "%~1"=="appimage" call :package appimage 13 || goto failed
)
echo.
echo === Ready: %CD%\build\linux ===
dir /b build\linux\pongocad*
if not defined NO_PAUSE pause
exit /b 0

:package
echo.
echo === %1 %2 ===
set again=
if defined FRESH set again=--no-cache
docker build %again% -t pongocad-%1:%2 -f packaging/linux/%1.Dockerfile . || exit /b 1
rem The build itself stays in a volume: it is much faster there, and the next one builds only what has changed.
docker run --rm -v "%CD%:/source:ro" -v pongocad-%1-%2:/build -v "%CD%\build\linux:/out" -e BUILD_DIR=/build -e COPY_TO=/out pongocad-%1:%2 sh /source/make-release-linux.sh
exit /b %ERRORLEVEL%

:failed
echo.
echo === It did not work. The reason is above. ===
if not defined NO_PAUSE pause
exit /b 1
