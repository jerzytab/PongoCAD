# ADR 0064: Project properties and background colour

## Status

Accepted.

## Context

The drawing area had a fixed, dark colour. Many people prefer a light background, and different projects are easier to tell apart when they look different. In AutoCAD the
background colour is a setting of the program.

## Decision

1. **Colours belong to the drawing** (`ProjectSettings` in `Document`) together with the name of the project, the author and remarks. The command DWGPROPS (File → Project
   Properties) changes them as one step that can be undone.
2. **A drawing without its own colours** takes the defaults of the program. The window can change them, so one background for all drawings is possible too.
3. **The grid** is matched to the background unless it has its own colour. The default grid colour works only with the default background.
4. **On a light background** nearly white lines are black, as on a sheet. The cursor, the coordinate system icon and labels are dark too. The data of objects do not change.
5. **The `.pongo` file** has schema 32, but only when the project has some properties.

6. **The block editor** has another background, so that it is seen at once that this is not the drawing. It is matched to the one of the drawing: a dark one gets lighter, a light one
   darker, and never so much that lines would change their colours. Settings → Appearance can give it a fixed colour.

## Consequences

- Sheets and plots stay white.
- DXF has no place for these data. The program says so when saving.
- Black lines on a dark background are still black, as in AutoCAD.
