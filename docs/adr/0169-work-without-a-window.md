# ADR 0169: Work without a window

## Status

Accepted.

## Context

Somebody with forty drawings to send as PDF, or a server that prepares them every night, should not have to open each one.

## Decision

1. **Options of the program itself**, `--convert pdf|dxf|dwg|pongo`, and not another program. It reads, writes and prints with the very same code as the windows do. Without such
   an option everything stays as it was: a file given alone is opened.
2. **`PongoCAD.com` beside `PongoCAD.exe` on Windows.** A program with windows has no output in a terminal, and the terminal does not wait for it. The small one is found first when
   `PongoCAD` is typed; it starts the other one with its own output and waits for the result. It uses only the functions of Windows, so it weighs little and needs no library.
3. **The names of formats and options are not translated**, as a script has to work in every language of the program. Messages are.
4. **Nothing is replaced without `--overwrite`.** The result is 0 when all went well, 1 when some file did not, and 2 when the command itself was wrong. One bad file does not stop
   the others.
5. **What is lost is told** under the name of the file, such as objects left out of a DWG file.

## Consequences

- On Linux without a screen the program uses the `offscreen` platform of Qt, so it works on a server.
- Scripts are not run from a terminal yet. That waits for the architecture of modules, which decides what they may do.
