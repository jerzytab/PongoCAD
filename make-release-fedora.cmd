@echo off
rem Makes the package for Fedora on Windows, in a container of Docker Desktop:
rem   build\fedora\microcad-<version>-1.fc<fedora>.x86_64.rpm
rem Another Fedora can be given before: set FEDORA=43

setlocal
cd /d "%~dp0"
if not defined FEDORA set FEDORA=latest
docker info >nul 2>nul || (echo Start Docker Desktop first.& goto failed)
docker build -t microcad-fedora:%FEDORA% --build-arg FEDORA=%FEDORA% -f packaging/linux/Dockerfile . || goto failed
if not exist build\fedora mkdir build\fedora
rem The build itself stays in a volume: it is much faster there, and the next one builds only what has changed.
docker run --rm -v "%CD%:/source:ro" -v microcad-fedora-%FEDORA%:/build -v "%CD%\build\fedora:/out" -e BUILD_DIR=/build microcad-fedora:%FEDORA% sh -c "sh /source/make-release-fedora.sh && cp /build/packages/*.rpm /out/" || goto failed
echo.
echo === Ready: %CD%\build\fedora ===
dir /b build\fedora\*.rpm
if not defined NO_PAUSE pause
exit /b 0

:failed
echo.
echo === It did not work. The reason is above. ===
if not defined NO_PAUSE pause
exit /b 1
