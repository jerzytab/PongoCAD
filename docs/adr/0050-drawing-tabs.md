# ADR 0050: Several open drawings in tabs

- Status: accepted
- Date: 2026-12-22

## Decision

1. Every drawing has a tab, and the first of the tabs is "Start". The drawing shown lies in the fields of `MainWindow` (`document_`,
   `undoStack_` and their neighbours), so tools and panels did not change. The others wait in `drawings_` together with undo, views,
   the history of layers and the block editor.
2. Changing the tab ends the running command and the editing of a text. The selection is not remembered.
3. The program starts with "Start", without a drawing. NEW and opening a file add a tab. A file already open is only shown; a drawing
   cannot be saved to a file open in another tab either.
4. CLOSE (Ctrl+F4) and CLOSEALL ask about saving only for modified drawings. "Cancel" stops them. Without drawings "Start" stays, and
   commands that need a drawing are greyed out.
5. The automatic copy is separate for every drawing and has a random name. After a crash the program offers to restore all copies.

## Limits

- Two drawings are not visible at once (Cascade, Tile), and tabs cannot be reordered.
