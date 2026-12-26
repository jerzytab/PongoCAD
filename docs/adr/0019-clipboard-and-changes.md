# ADR 0019: Clipboard, array, stretching and matching

## Status
Accepted.

## Context
Objects have to be carried between drawings, and these have their own tables of layers,
linetypes, styles and blocks. IDs of one drawing mean nothing in another.

## Decision
1. **The contents of the clipboard are a small `Document`** with copies of the objects and only
   the tables they use (`copyOfObjects`). It goes to the system clipboard as JSON of the
   `.pongo` format, so it works between windows of the program and passes the same checks as
   a file.
2. **`PasteCommand` matches the tables by name.** The definition of the target drawing wins;
   missing ones are added and disappear with undo. Linetypes are an exception, their table only
   grows. An added layer is visible and unlocked.
3. **Tools do not know Qt.** Copying goes through `ToolHost::copyToClipboard`, and the objects
   to paste wait in `ToolSettings::pasted`.
4. **An array is ordinary copies**, with no link to the original. At most 100,000 new objects.
5. **STRETCH** always asks for a window. It moves the points in the window; circles, ellipses,
   texts and blocks whole, by their centre or insertion point. An arc keeps its sagitta.
6. **MATCHPROP** carries over the layer, the colour and the line, and between objects of the same
   kind also the style of a text, dimension or hatch. When several objects are selected,
   they are the target and the source is picked.

## Consequences
- A viewport cannot be copied to the clipboard.
- Other programs cannot read the objects from the clipboard.
- After a change of the original the array has to be made again.
- The preview shows at most 2000 shapes.
