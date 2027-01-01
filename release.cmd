@echo off
rem release.cmd tests   asks GitHub whether the last commit here has passed all the tests
rem release.cmd sign    lists the sums of the files in build\package\packages and signs the list
rem See docs\RELEASING.md.
setlocal
for %%D in ("%ProgramFiles%\Git" "%LOCALAPPDATA%\Programs\Git") do if exist "%%~D\bin\bash.exe" set "GIT_DIR_=%%~D"
if not defined GIT_DIR_ echo Git for Windows was not found.& exit /b 1
"%GIT_DIR_%\bin\bash.exe" "%~dp0packaging/release.sh" %*
exit /b %ERRORLEVEL%
