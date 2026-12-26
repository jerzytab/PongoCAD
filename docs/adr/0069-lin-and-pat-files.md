# ADR 0069: Linetypes and hatch patterns from .lin and .pat files

## Status

Accepted.

## Context

Users have their own linetypes and patterns, and those of AutoCAD. PongoCAD offered only its built-in ones ([ADR 0011](0011-line-styles.md), [ADR 0013](0013-hatches.md)). Files of
Autodesk must not be a part of PongoCAD, but the user may read those they have.

## Decision

1. **`io_patterns`** reads the text of both kinds of files. It needs no Qt. A definition that makes no sense is left out and named in the console; the rest is loaded.
2. **Linetypes go into the drawing**, as in AutoCAD: "Load from File..." in the window of LINETYPE. One undo step takes them back to what they were. Closing the window with Cancel keeps
   them.
3. **Hatch patterns stay with the program**, because a hatch keeps its own copy of the pattern. They are saved in `patterns.pat` in the data folder of the user and are read at the
   start. A pattern of the user goes before one of PongoCAD with the same name; removing it brings the built-in one back.
4. **Symbols** (`[BOX,ltypeshp.shx,...]`) are drawn from the compiled `.shx` file, looked for next to the `.lin` file and then in the folders of an installed AutoCAD. They become strokes
   of the linetype ([ADR 0056](0056-marks-in-linetypes.md)), so the drawing does not need the file any more. Without it the dashes are loaded alone, and the window says so before.
5. **Units**: the numbers are taken as millimetres. For `acad.lin`, `acad.pat` and files with `;%UNITS=INCH` inches are proposed; the window lets one change it.
6. **Encoding**: UTF-8, and when the bytes are not, the code page of Windows, in which AutoCAD writes them.
7. A symbol that stands in a gap in place of the line, e.g. of a zigzag, does not stick out past the ends of an open line.
8. A hatch turns into a plain tint only when its lines are dense to the eye: mostly empty lines, as in GRAVEL, may lie close together.

## Consequences

- Turning a text in a linetype (`R=`, `A=`, `U=`) is ignored: texts always go along the line and never upside down.
- Sources of shapes (`.shp`) are not read, only the compiled `.shx`.
- A pattern replaced on the list does not change hatches already drawn.
- Lines are not written to `.lin` files.
